#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <model/core/rational.h>
#include <plan/plan_edit.h>
#include <plan/plan_json.h>
#include <plan/plan_lines.h>
#include <realization/line.h>
#include <realization/movement.h>
#include <realization/performer_part.h>
#include <realization/playability.h>
#include <realization/work.h>
#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/export.h>
#include <ursatz_composer/render.h>

#include "render/movement_build.h"
#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

/*
 * Gate 2 of P75 (R-838): the piano playability of pieces and themes. Each case is composed through the API with `keyboard {}` (it must compose as without it: the
 * same plan but the `keyboard` member) and its plan is rendered three times: without `keyboard`, with {fit, chords} and with {fit, pattern} (plan_clone,
 * plan_set_keyboard, plan_render, rendered_plan_work). For both keyboard renders:
 *   - the playability check of the piano part finds nothing;
 *   - every melody note (by its performer note id) has the pitch, the onset and the duration it has without `keyboard`;
 *   - every bass note has its pitch and onset, or has left on a key a melody note sounds;
 *   - at most 25 % of the notes change (staff, duration or pitch) or leave, at most 20 % of the inner notes move (their pitch changes) and at most 8 % leave;
 *   - the pedal: `chords` gives one marking for each chord span of the render (less the ones R-832 skips: a chord that starts before the last marking ended, an
 *     empty one after clipping to the end of the piece); `pattern` follows R-829: none for alberti, oom-pah, octave-pulse, ostinato and compound-oom-pah, one for each
 *     chord that starts inside the accompaniment for block, arpeggiated, arpeggio-eight, arpeggio-wave and planed-chords; a case with a marking has controller 64 in its
 *     MIDI and `<pedal` in its MusicXML, a case with none has neither.
 * The cases (run with the name; `smoke` runs the rounded binary in block chords and the theme in block chords at seed 1):
 *   pieces  the 36 piece requests of phases/P75-measure/make_corpus.sh: rounded binary, ternary of 12 bars and minuet, in block, arpeggiated, alberti and oom-pah, tempo 96,
 *           seeds 1 to 3;
 *   k11     the rounded binary, the ternary of 12 bars and the minuet with michelle.pattern.arpeggio-eight, .arpeggio-wave, .octave-pulse and .planed-chords at seed 1;
 *   themes  the theme of make_corpus.sh in 4/4 C major (the motif `3:q 2:e 1:e 2:q 3:q | 5:h 4:q 3:q`, a period) with each of the ten patterns at seeds 1 and 2.
 * Measured (each case's notes counted for both keyboard renders; changed counts the notes that change or leave, moved the inner notes whose pitch changes; the worst share of a
 * case, with the case and the pedal mode it is at), 4 cores, each test alone:
 *   pieces  36 cases, 22,094 notes, changed 761, moved 126, left 8, markings 1,362; worst changed 0.1250 (ter-block-1 chords), moved 0.1000 (ter-block-2 chords), left 0.0061 (rb-oom-pah-1 chords); 36.7 s
 *   k11     12 cases,  6,606 notes, changed 198, moved  26, left 8, markings   602; worst changed 0.1027 (ter-planed-chords-1 chords), moved 0.0438 (same), left 0.0085 (rb-octave-pulse-1 chords); 10.9 s
 *   themes  20 cases,  3,986 notes, changed 104, moved  30, left 0, markings   270; worst changed 0.0511 (t-block-1 chords), moved 0.0250 (t-ostinato-2 chords), left 0; 189.6 s
 *   smoke    2 cases,    766 notes, changed  54, moved  10, left 2, markings    60; 5.6 s
 * The floors are the prototype's worst (phases/P75-measure/floors.txt: changed 0.1652, moved 0.1000, left 0.0357 with the pedal none and chords) with margin; composer/docs/testing/p75-sweep.md
 * records the table.
 */

#define SHARE_CHANGED 0.25
#define SHARE_MOVED 0.20
#define SHARE_LEFT 0.08

static int g_failures = 0;
static const char *g_case = "";

static void fail(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void fail(const char *format, ...) {
    va_list args;
    va_start(args, format);
    fprintf(stderr, "FAIL %s: ", g_case);
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
    g_failures++;
}

typedef enum { ROLE_MELODY, ROLE_BASS, ROLE_INNER } Role;

typedef struct {
    char id[REALIZATION_ID_MAX];
    int midi;
    Rational on;
    Rational length;
    int staff;
    Role role;
} Note;

typedef struct {
    Note *notes; /* sorted by id */
    size_t count;
    size_t pedals;
    size_t expected_pedals;
    size_t findings;
    size_t midi_down;
    size_t xml_pedals;
} Render;

typedef enum { KEYBOARD_NONE, KEYBOARD_CHORDS, KEYBOARD_PATTERN } Mode;

static int compare_notes(const void *a, const void *b) {
    return strcmp(((const Note *)a)->id, ((const Note *)b)->id);
}

static const Note *find_note(const Render *render, const char *id) {
    Note key;
    snprintf(key.id, sizeof(key.id), "%s", id);
    return bsearch(&key, render->notes, render->count, sizeof(Note), compare_notes);
}

static Role role_of(const Movement *movement, const PerformerNote *note) {
    if (note->derivation.source_count == 0) {
        return ROLE_INNER;
    }
    for (size_t l = 0; l < movement_line_count(movement); l++) {
        Line *line = movement_line_at(movement, l);
        if (line_note_named(line, note->derivation.sources[0]) != NULL) {
            return line_role(line) == LINE_ROLE_MELODY ? ROLE_MELODY : line_role(line) == LINE_ROLE_BASS ? ROLE_BASS : ROLE_INNER;
        }
    }
    return ROLE_INNER;
}

/* Controller 64 messages at 127 in a MIDI file. */
static size_t pedal_downs(const unsigned char *data, size_t size) {
    size_t down = 0;
    for (size_t i = 0; i + 2 < size; i++) {
        down += (data[i] & 0xF0) == 0xB0 && data[i + 1] == 0x40 && data[i + 2] == 0x7F ? 1 : 0;
    }
    return down;
}

static size_t count_text(const char *text, const char *needle) {
    size_t count = 0;
    for (const char *at = strstr(text, needle); at != NULL; at = strstr(at + 1, needle)) {
        count++;
    }
    return count;
}

static Rational earlier(Rational a, Rational b) {
    return rational_cmp(a, b) <= 0 ? a : b;
}

/* The markings R-832 and R-829 give a render: a marking for each chord, clipped to the end of the piece (`chords`), or only for the chords that start inside an
   accompaniment whose pattern asks for a pedal, clipped to that accompaniment's end (`pattern`); a chord that starts before the last marking ended is skipped. */
static size_t expected_markings(const RenderedPlan *rendered, Mode mode, bool pattern_asks) {
    size_t count = 0;
    Rational written = rational_ratio(0, 1);
    bool any = false;
    for (size_t i = 0; mode != KEYBOARD_NONE && i < rendered->chord_count; i++) {
        const TimeSpan *chord = &rendered->chords[i];
        Rational end = earlier(chord->end.value, rendered->piece_end);
        if (mode == KEYBOARD_PATTERN) {
            bool inside = false;
            for (size_t a = 0; pattern_asks && !inside && a < rendered->accompaniment_count; a++) {
                const TimeSpan *span = &rendered->accompaniments[a].span;
                if (rational_cmp(span->start.value, chord->start.value) <= 0 && rational_cmp(chord->start.value, span->end.value) < 0) {
                    inside = true;
                    end = earlier(end, span->end.value);
                }
            }
            if (!inside) {
                continue;
            }
        }
        if (rational_cmp(end, chord->start.value) <= 0 || (any && rational_cmp(chord->start.value, written) < 0)) {
            continue;
        }
        count++;
        written = end;
        any = true;
    }
    return count;
}

/* Renders a clone of `plan` with the keyboard choices of `mode` (none: the plan without the member) and reads the piano part. */
static bool render_case(const Plan *plan, Mode mode, bool pattern_asks, Render *out) {
    memset(out, 0, sizeof(*out));
    Plan *clone = NULL;
    if (plan_clone(plan, &clone) != PLAN_OK) {
        fail("plan_clone");
        return false;
    }
    const PlanKeyboard chords = {PLAN_KEYBOARD_HANDS_FIT, PLAN_KEYBOARD_PEDAL_CHORDS};
    const PlanKeyboard pattern = {PLAN_KEYBOARD_HANDS_FIT, PLAN_KEYBOARD_PEDAL_PATTERN};
    const PlanKeyboard *keyboard = mode == KEYBOARD_CHORDS ? &chords : mode == KEYBOARD_PATTERN ? &pattern : NULL;
    bool ok = plan_set_keyboard(clone, keyboard) == PLAN_OK;
    RenderedPlan rendered;
    PlanExportError error;
    memset(&rendered, 0, sizeof(rendered));
    ok = ok && plan_export_render(clone, &rendered, &error) == PLAN_EXPORT_OK;
    Work *work = NULL;
    PlanExportOptions options = plan_export_options_default();
    ok = ok && rendered_plan_work(&rendered, &options, test_knowledge(), &work, &error) == PLAN_EXPORT_OK;
    if (!ok) {
        fail("render (mode %d)", (int)mode);
        rendered_plan_destroy(&rendered);
        plan_destroy(clone);
        return false;
    }
    const Movement *movement = work_movement_at(work, 0);
    PerformerPart *part = movement_part_named((Movement *)movement, "piano");
    const Instrument *piano = knowledge_snapshot_instrument(test_knowledge(), "omt.instrument.piano");
    if (part == NULL || piano == NULL) {
        fail("no piano part");
        ok = false;
    } else {
        out->count = performer_part_note_count(part);
        out->notes = (Note *)calloc(out->count + 1, sizeof(Note));
        ok = out->notes != NULL;
        for (size_t i = 0; ok && i < out->count; i++) {
            const PerformerNote *note = performer_part_note_at(part, i);
            Note *entry = &out->notes[i];
            snprintf(entry->id, sizeof(entry->id), "%s", note->id);
            entry->midi = note->midi;
            entry->on = note->onset.value;
            entry->length = note->duration.value;
            entry->staff = note->staff;
            entry->role = role_of(movement, note);
        }
        if (ok) {
            qsort(out->notes, out->count, sizeof(Note), compare_notes);
            out->pedals = performer_part_pedal_count(part);
            out->expected_pedals = expected_markings(&rendered, mode, pattern_asks);
            ok = playability_check(movement, part, piano, NULL, 0, &out->findings) == REALIZATION_OK;
        }
    }
    unsigned char *midi = NULL;
    size_t size = 0;
    char *xml = NULL;
    if (ok && rendered_plan_midi_bytes(test_knowledge(), &rendered, NULL, &midi, &size, &error) == PLAN_EXPORT_OK) {
        out->midi_down = pedal_downs(midi, size);
    } else if (ok) {
        fail("MIDI export");
    }
    if (ok && rendered_plan_musicxml_text(test_knowledge(), &rendered, NULL, &xml, &error) == PLAN_EXPORT_OK) {
        out->xml_pedals = count_text(xml, "<pedal");
    } else if (ok) {
        fail("MusicXML export");
    }
    free(midi);
    free(xml);
    work_destroy(work);
    rendered_plan_destroy(&rendered);
    plan_destroy(clone);
    if (!ok) {
        free(out->notes);
        out->notes = NULL;
    }
    return ok;
}

typedef struct {
    size_t cases, notes, changed, moved, left, markings;
    double worst_changed, worst_moved, worst_left;
    char at_changed[96], at_moved[96], at_left[96];
} Measure;

static bool sounds_at(const Render *base, int midi, Rational at) {
    for (size_t i = 0; i < base->count; i++) {
        const Note *melody = &base->notes[i];
        Rational end;
        if (melody->role == ROLE_MELODY && melody->midi == midi && rational_cmp(melody->on, at) <= 0 && rational_add(melody->on, melody->length, &end) == RATIONAL_OK &&
            rational_cmp(at, end) < 0) {
            return true;
        }
    }
    return false;
}

/* The floors of one keyboard render against the render without `keyboard`. */
static void check_floors(const Render *base, const Render *fitted, Mode mode, bool pattern_asks, Measure *measure, const char *name) {
    const char *label = mode == KEYBOARD_CHORDS ? "chords" : "pattern";
    if (fitted->findings != 0) {
        fail("%s: the fitted piano part has %zu playability findings", label, fitted->findings);
    }
    size_t changed = 0, left = 0, inner = 0, moved = 0;
    for (size_t i = 0; i < base->count; i++) {
        const Note *was = &base->notes[i];
        const Note *now = find_note(fitted, was->id);
        inner += was->role == ROLE_INNER ? 1 : 0;
        if (now == NULL) {
            left++;
            changed++;
            if (was->role == ROLE_MELODY) {
                fail("%s: melody note %s left", label, was->id);
            } else if (was->role == ROLE_BASS && !sounds_at(base, was->midi, was->on)) {
                fail("%s: bass note %s left on a key no melody note sounds", label, was->id);
            }
            continue;
        }
        bool differs = now->staff != was->staff || now->midi != was->midi || !rational_equals(now->length, was->length);
        changed += differs ? 1 : 0;
        moved += was->role == ROLE_INNER && now->midi != was->midi ? 1 : 0;
        if (was->role == ROLE_MELODY && (now->midi != was->midi || !rational_equals(now->on, was->on) || !rational_equals(now->length, was->length))) {
            fail("%s: melody note %s changed", label, was->id);
        }
        if (was->role == ROLE_BASS && (now->midi != was->midi || !rational_equals(now->on, was->on))) {
            fail("%s: bass note %s changed pitch or onset", label, was->id);
        }
    }
    double share_changed = base->count > 0 ? (double)changed / (double)base->count : 0.0;
    double share_moved = inner > 0 ? (double)moved / (double)inner : 0.0;
    double share_left = base->count > 0 ? (double)left / (double)base->count : 0.0;
    if (share_changed > SHARE_CHANGED || share_moved > SHARE_MOVED || share_left > SHARE_LEFT) {
        fail("%s: changed %.4f (floor %.2f), moved %.4f (%.2f), left %.4f (%.2f)", label, share_changed, SHARE_CHANGED, share_moved, SHARE_MOVED, share_left, SHARE_LEFT);
    }
    /* the pedal */
    if (fitted->pedals != fitted->expected_pedals) {
        fail("%s: %zu pedal markings, expected %zu", label, fitted->pedals, fitted->expected_pedals);
    }
    if (mode == KEYBOARD_PATTERN && !pattern_asks && fitted->pedals != 0) {
        fail("%s: a pattern with no pedal wrote %zu markings", label, fitted->pedals);
    }
    if (mode == KEYBOARD_PATTERN && pattern_asks && fitted->pedals == 0) {
        fail("%s: a pattern with a pedal wrote none", label);
    }
    if (fitted->pedals > 0 ? (fitted->midi_down < fitted->pedals || fitted->xml_pedals == 0) : (fitted->midi_down != 0 || fitted->xml_pedals != 0)) {
        fail("%s: %zu markings, %zu controller 64 at 127 in the MIDI, %zu <pedal in the MusicXML", label, fitted->pedals, fitted->midi_down, fitted->xml_pedals);
    }
    measure->notes += base->count;
    measure->changed += changed;
    measure->moved += moved;
    measure->left += left;
    measure->markings += fitted->pedals;
    if (share_changed > measure->worst_changed) {
        measure->worst_changed = share_changed;
        snprintf(measure->at_changed, sizeof(measure->at_changed), "%s %s", name, label);
    }
    if (share_moved > measure->worst_moved) {
        measure->worst_moved = share_moved;
        snprintf(measure->at_moved, sizeof(measure->at_moved), "%s %s", name, label);
    }
    if (share_left > measure->worst_left) {
        measure->worst_left = share_left;
        snprintf(measure->at_left, sizeof(measure->at_left), "%s %s", name, label);
    }
}

/* Composes the request (`piece`: wrapped as a piece request) at `seed` with the keyboard member `keyboard` (JSON text, NULL for none); the plan file text, or NULL
   when it does not compose. */
static char *compose(const char *body, bool piece, unsigned seed, bool with_keyboard) {
    cJSON *request = cJSON_Parse(body);
    assert(request != NULL);
    if (piece) {
        cJSON *wrapper = cJSON_CreateObject();
        assert(wrapper && cJSON_AddItemToObject(wrapper, "request", request));
        request = wrapper;
    }
    cJSON *target = piece ? cJSON_GetObjectItemCaseSensitive(request, "request") : request;
    if (with_keyboard) {
        assert(cJSON_AddItemToObject(target, "keyboard", cJSON_CreateObject()));
    }
    assert(cJSON_AddNumberToObject(request, "seed", seed) != NULL && cJSON_AddFalseToObject(request, "check") != NULL);
    assert(cJSON_AddFalseToObject(request, "midi") != NULL && cJSON_AddFalseToObject(request, "musicxml") != NULL && cJSON_AddFalseToObject(request, "plain_midi") != NULL);
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    ComposerResponse response;
    UrsatzStatus status = piece ? composer_api_piece(test_context(), printed, NULL, &response) : composer_api_theme(test_context(), printed, NULL, &response);
    free(printed);
    char *plan = status == URSATZ_OK && response.plan_json != NULL ? strdup(response.plan_json) : NULL;
    if (status != URSATZ_OK) {
        fail("does not compose: %s at %s", response.error.message, response.error.path);
    }
    composer_response_destroy(&response);
    return plan;
}

static Plan *read_plan(const char *json) {
    Plan *plan = NULL;
    PlanJsonError error;
    if (plan_from_json(test_knowledge(), json, composer_plan_read_hooks(), &plan, &error) != PLAN_OK) {
        fail("plan: %s", error.message);
        return NULL;
    }
    return plan;
}

/* Whether the smoke test is running: a theme takes about 5 s to compose, so it is composed once there, with keyboard {}, and not again without it. */
static bool g_smoke = false;

/* One case: `keyboard {}` composes as without it, then the three renders and the floors. */
static void run_case(const char *name, const char *body, bool piece, unsigned seed, bool pattern_asks, Measure *measure) {
    g_case = name;
    char *with = compose(body, piece, seed, true);
    char *plain = with != NULL && (piece || !g_smoke) ? compose(body, piece, seed, false) : NULL;
    if (with == NULL || (plain == NULL && (piece || !g_smoke))) {
        free(plain);
        free(with);
        return;
    }
    cJSON *a = plain != NULL ? cJSON_Parse(plain) : NULL;
    cJSON *b = cJSON_Parse(with);
    if (b == NULL || cJSON_GetObjectItemCaseSensitive(b, "keyboard") == NULL) {
        fail("the plan with keyboard {} has no keyboard member");
    } else if (a != NULL) {
        cJSON_DeleteItemFromObjectCaseSensitive(b, "keyboard");
        if (!cJSON_Compare(a, b, true)) {
            fail("keyboard {} changed the plan beyond its keyboard member");
        }
    }
    cJSON_Delete(a);
    cJSON_Delete(b);
    Plan *plan = read_plan(with);
    free(plain);
    free(with);
    if (plan == NULL) {
        return;
    }
    Render base, chords, pattern;
    memset(&base, 0, sizeof(base));
    memset(&chords, 0, sizeof(chords));
    memset(&pattern, 0, sizeof(pattern));
    bool ok = render_case(plan, KEYBOARD_NONE, pattern_asks, &base);
    ok = ok && render_case(plan, KEYBOARD_CHORDS, pattern_asks, &chords);
    bool pattern_ok = ok && render_case(plan, KEYBOARD_PATTERN, pattern_asks, &pattern);
    if (ok && base.pedals != 0) {
        fail("the render without keyboard has %zu pedal markings", base.pedals);
    }
    if (ok) {
        measure->cases++;
        check_floors(&base, &chords, KEYBOARD_CHORDS, pattern_asks, measure, name);
    }
    if (pattern_ok) {
        check_floors(&base, &pattern, KEYBOARD_PATTERN, pattern_asks, measure, name);
    }
    free(base.notes);
    free(chords.notes);
    free(pattern.notes);
    plan_destroy(plan);
}

static bool pattern_asks_pedal(const char *pattern) {
    static const char *const ASKS[] = {"block", "arpeggiated", "michelle.pattern.arpeggio-eight", "michelle.pattern.arpeggio-wave", "michelle.pattern.planed-chords"};
    for (size_t i = 0; i < sizeof(ASKS) / sizeof(ASKS[0]); i++) {
        if (strcmp(pattern, ASKS[i]) == 0) {
            return true;
        }
    }
    return false;
}

static void piece_request(char *out, size_t size, const char *form, const char *meter, bool twelve, const char *pattern) {
    snprintf(out, size,
             "{\"schema\":\"ursatz-piece-request\",\"schema_version\":2,\"form\":\"%s\",\"key\":\"C\",\"material\":\"major\",\"meter\":\"%s\",\"tempo\":96%s,"
             "\"accompaniment\":{\"pattern\":\"%s\"}}",
             form, meter, twelve ? ",\"bars\":12" : "", pattern);
}

static void theme_request(char *out, size_t size, const char *pattern) {
    snprintf(out, size,
             "{\"schema\":\"ursatz-theme-request\",\"schema_version\":2,\"into\":\"period\",\"key\":\"C\",\"material\":\"major\",\"meter\":\"4/4\",\"bars\":8,"
             "\"cadence\":\"PAC\",\"development\":\"balanced\",\"motives\":[{\"id\":\"A\",\"form\":\"full\",\"degrees\":\"3:q 2:e 1:e 2:q 3:q | 5:h 4:q 3:q\","
             "\"pickup\":\"0\",\"harmony\":null,\"features\":[],\"role\":\"melodic\"}],\"slots\":{\"basic\":\"A\"},\"accompaniment\":{\"pattern\":\"%s\"}}",
             pattern);
}

static const char *const FORMS[3][3] = {{"rounded-binary", "4/4", "rb"}, {"ternary", "4/4", "ter"}, {"minuet", "3/4", "min"}};

static void sweep_pieces(Measure *measure) {
    static const char *const PATTERNS[] = {"block", "arpeggiated", "alberti", "oom-pah"};
    for (size_t f = 0; f < 3; f++) {
        for (size_t p = 0; p < 4; p++) {
            for (unsigned seed = 1; seed <= 3; seed++) {
                char body[1024], name[64];
                piece_request(body, sizeof(body), FORMS[f][0], FORMS[f][1], f == 1, PATTERNS[p]);
                snprintf(name, sizeof(name), "%s-%s-%u", FORMS[f][2], PATTERNS[p], seed);
                run_case(name, body, true, seed, pattern_asks_pedal(PATTERNS[p]), measure);
            }
        }
    }
}

static void sweep_k11(Measure *measure) {
    static const char *const PATTERNS[] = {"michelle.pattern.arpeggio-eight", "michelle.pattern.arpeggio-wave", "michelle.pattern.octave-pulse", "michelle.pattern.planed-chords"};
    for (size_t f = 0; f < 3; f++) {
        for (size_t p = 0; p < 4; p++) {
            char body[1024], name[96];
            piece_request(body, sizeof(body), FORMS[f][0], FORMS[f][1], f == 1, PATTERNS[p]);
            snprintf(name, sizeof(name), "%s-%s-1", FORMS[f][2], strrchr(PATTERNS[p], '.') + 1);
            run_case(name, body, true, 1, pattern_asks_pedal(PATTERNS[p]), measure);
        }
    }
}

static void sweep_themes(Measure *measure) {
    static const char *const PATTERNS[] = {"block", "arpeggiated", "alberti", "oom-pah", "michelle.pattern.arpeggio-eight", "michelle.pattern.arpeggio-wave",
                                           "michelle.pattern.ostinato", "michelle.pattern.octave-pulse", "michelle.pattern.planed-chords", "michelle.pattern.compound-oom-pah"};
    for (size_t p = 0; p < sizeof(PATTERNS) / sizeof(PATTERNS[0]); p++) {
        for (unsigned seed = 1; seed <= 2; seed++) {
            char body[2048], name[96];
            theme_request(body, sizeof(body), PATTERNS[p]);
            const char *dot = strrchr(PATTERNS[p], '.');
            snprintf(name, sizeof(name), "t-%s-%u", dot ? dot + 1 : PATTERNS[p], seed);
            run_case(name, body, false, seed, pattern_asks_pedal(PATTERNS[p]), measure);
        }
    }
}

static void sweep_smoke(Measure *measure) {
    char body[2048];
    piece_request(body, sizeof(body), "rounded-binary", "4/4", false, "block");
    run_case("rb-block-1", body, true, 1, true, measure);
    theme_request(body, sizeof(body), "block");
    run_case("t-block-1", body, false, 1, true, measure);
}

static void print_measure(const char *kind, const Measure *m) {
    printf("piano sweep %-7s cases %3zu notes %6zu changed %5zu moved %5zu left %4zu markings %5zu | worst changed %.4f (%s), moved %.4f (%s), left %.4f (%s)\n", kind,
           m->cases, m->notes, m->changed, m->moved, m->left, m->markings, m->worst_changed, m->at_changed, m->worst_moved, m->at_moved, m->worst_left, m->at_left);
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "smoke";
    Measure measure;
    memset(&measure, 0, sizeof(measure));
    if (strcmp(mode, "pieces") == 0) {
        sweep_pieces(&measure);
    } else if (strcmp(mode, "k11") == 0) {
        sweep_k11(&measure);
    } else if (strcmp(mode, "themes") == 0) {
        sweep_themes(&measure);
    } else if (strcmp(mode, "smoke") == 0) {
        g_smoke = true;
        sweep_smoke(&measure);
    } else {
        fprintf(stderr, "usage: test_piano_sweep pieces|k11|themes|smoke\n");
        return 2;
    }
    print_measure(mode, &measure);
    if (g_failures > 0) {
        printf("test_piano_sweep %s: %d checks failed\n", mode, g_failures);
        return 1;
    }
    printf("test_piano_sweep %s: ok\n", mode);
    return 0;
}
