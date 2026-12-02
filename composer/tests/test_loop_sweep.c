#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * Gate 2 of P76 (R-851): the lines and the passes of game loops on the ten loops of fixtures/loop (the connecting phrase loops of P71, the knight example and the
 * loop and ending case; phases/P76-measure), each part a test of its own.
 *   - lines: each loop at seeds 1 to 5 with `hd` (harmony below, breaking at the cadences, and the groove of the meter) and with `cl` (harmony above, a
 *     counter-melody below, the octave-pulse and arpeggio-eight layers over a block accompaniment), each composed also without lines (`hd` against the request
 *     as it is, `cl` against it with the block accompaniment). Every one of the 100 composes; the melody of the sections is the same in 100 and the bass in every
 *     `hd`; voice 31 sounds under at least 90 % of the melody notes; every harmony note is in the material of its key (the minor's raised sixth and seventh
 *     allowed), those of the second half of each connecting phrase too; the drums sound in every full bar of every section (`hd`); a counter-melody note sounds
 *     in every section (`cl`); the layers write at least one note (`cl`); no line note falls in the seam or the material; the ending version's intro and body
 *     inner voices 11 to 48 are the loop's in all 100;
 *   - regenerate: knight-example, tritone-chromatic and minor-tritone-chromatic-3-4 section `c`, loop-and-ending section `a`, each with `hd` and `hc` (harmony below,
 *     counter-melody above) at seeds 1 to 3, composed and then regenerated at seed + 100 with the lanes all and melody: 48 of 48 compose; the line voices (11 to 28,
 *     31, 32 and 41 to 48) outside the section are as they were; the harmony sounds under at least 90 % of the section's melody; the drums sound in every bar of
 *     the section (`hd`); the ending's intro and body lines are the regenerated loop's; a regenerate with layers is refused with R-840's text;
 *   - passes: each loop with `hd` at seed 1 and `passes` of count 2, 3 and 4 with every energy the count allows (rise, fall and hold; peak 2 of 3 and peak 3 of 4):
 *     `holds` in each of the 110; the loop is the intro and count times the loop's length, in the response and in the markers of the MIDI file, and no note
 *     falls after it; the intensity rows rise, fall or hold as the energy says (a peak row above every other);
 *   - smoke: the knight loop with `hd` and passes of count 3 (rise) at seed 1: the lines checks and `holds`.
 * Run with `lines`, `regenerate`, `passes` or `smoke`, and with `measure` for every part, printing the measures and counting the failed checks instead of stopping at
 * the first.
 * Measured: lines 100 of 100 compose, the melody equal in 100, the bass in 50 of 50 `hd`, voice 31 under the melody at least 0.917 (mean 0.983), every harmony note in key,
 * the drums in every one of 1,240 bars (50 of 50 `hd`), a counter-melody note in every section (50 of 50 `cl`), at least 114 layer notes, the ending's lines equal in 100;
 * regenerate 48 of 48 compose, the other lines equal in 48, the harmony under at least 0.915 of the section's melody, the drums in every bar of the section in 24 of 24 `hd`,
 * the ending's lines equal in 48, the layers refused; passes 110 of 110 hold, span and have the shape the energy says. Wall time on 4 cores, one test at a time: lines
 * 91 s, regenerate 26 s, passes 54 s, smoke 1 s (docs/testing/p76-sweep.md).
 */

#define FIXTURE(name) COMPOSER_FIXTURE_DIR "/" name
#define REFUSAL \
    "layers replace the accompaniment, so a section with layers cannot be written again: compose the piece again, or take the layers out first"

static const char *LOOPS[] = {"dominant-pivot",     "knight-example",           "loop-and-ending",         "mediant-common-tone",
                              "tritone-chromatic",  "tritone-chromatic-8",      "tritone-chromatic-abrupt", "tritone-common-tone",
                              "tritone-direct-abrupt", "minor-tritone-chromatic-3-4"};
#define LOOP_COUNT (sizeof(LOOPS) / sizeof(LOOPS[0]))

typedef enum { HD, HC, CL } Kind;

static bool MEASURE = false;
static const char *g_case = "";
static unsigned g_seed = 0;
static int g_failures = 0;

/* A check that names the case and the seed it failed on; the measure run goes on and counts, the test stops. */
#define SWEEP_CHECK(condition) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "%s seed %u: %s (line %d)\n", g_case, g_seed, #condition, __LINE__); \
            g_failures++; \
            if (!MEASURE) { \
                exit(1); \
            } \
        } \
    } while (0)

/* --- requests ------------------------------------------------------------------------------------- */

static const cJSON *member(const cJSON *object, const char *name) { return cJSON_GetObjectItemCaseSensitive(object, name); }

/* The groove of the loop's meter for `hd`. */
static const char *groove_of(const cJSON *piece) {
    const cJSON *meter = member(piece, "meter");
    const char *text = cJSON_IsString(meter) ? meter->valuestring : "4/4";
    return strcmp(text, "3/4") == 0 ? "omt.pattern.triple-backbeat" : strcmp(text, "6/8") == 0 ? "omt.pattern.compound-rock-beat" : "omt.pattern.rock-beat";
}

/* The piece request of a loop with `kind` lines (`with` false: none); `cl` and its comparison take the block accompaniment, as layers replace an accompaniment (R-822). */
static cJSON *piece_request(const char *loop, Kind kind, bool with) {
    char path[256];
    snprintf(path, sizeof path, FIXTURE("loop/%s.json"), loop);
    char *text = test_must_read_file(path, NULL);
    cJSON *piece = cJSON_Parse(text);
    free(text);
    assert(piece);
    if (kind == CL) {
        cJSON *accompaniment = cJSON_CreateObject();
        assert(accompaniment && cJSON_AddStringToObject(accompaniment, "pattern", "block"));
        cJSON_DeleteItemFromObjectCaseSensitive(piece, "accompaniment");
        assert(cJSON_AddItemToObject(piece, "accompaniment", accompaniment));
    }
    if (with) {
        char lines[512];
        if (kind == HD) {
            snprintf(lines, sizeof lines, "{\"harmony\": {\"side\": \"below\", \"break\": [\"cadence\"]}, \"drums\": {\"groove\": \"%s\"}}", groove_of(piece));
        } else if (kind == HC) {
            snprintf(lines, sizeof lines, "{\"harmony\": {\"side\": \"below\"}, \"counter_melody\": {\"side\": \"above\"}}");
        } else {
            snprintf(lines, sizeof lines,
                     "{\"harmony\": {\"side\": \"above\"}, \"counter_melody\": {\"side\": \"below\"}, "
                     "\"layers\": [\"michelle.pattern.octave-pulse\", \"michelle.pattern.arpeggio-eight\"]}");
        }
        cJSON *parsed = cJSON_Parse(lines);
        assert(parsed && cJSON_AddItemToObject(piece, "lines", parsed));
    }
    return piece;
}

typedef struct {
    ComposerResponse response;
    cJSON *document;
    cJSON *loop;   /* the first version's plan */
    cJSON *ending; /* the second's, NULL when the form has none */
} Run;

/* Composes the piece request (taken) at the seed; `edit` is the api request's other members (taken, or NULL), `midi` asks for the MIDI file. */
static UrsatzStatus compose(cJSON *piece, unsigned seed, bool midi, cJSON *from, cJSON *regenerate, Run *run) {
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", seed));
    if (midi) {
        assert(cJSON_AddTrueToObject(request, "midi") && cJSON_AddTrueToObject(request, "plain_midi"));
    }
    if (from) {
        assert(cJSON_AddItemToObject(request, "from", from) && cJSON_AddItemToObject(request, "regenerate", regenerate));
    }
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    assert(printed);
    memset(run, 0, sizeof *run);
    UrsatzStatus status = composer_api_piece(test_context(), printed, NULL, &run->response);
    free(printed);
    if (status == URSATZ_OK) {
        run->document = cJSON_Parse(run->response.json);
        assert(run->document);
        const cJSON *plans = member(run->document, "plans");
        assert(cJSON_IsObject(plans) && plans->child);
        run->loop = plans->child;
        run->ending = plans->child->next;
    } else {
        fprintf(stderr, "%s seed %u: %s: %s (%s)\n", g_case, g_seed, test_status_name(status), run->response.error.message, run->response.error.path);
    }
    return status;
}

static void run_destroy(Run *run) {
    cJSON_Delete(run->document);
    composer_response_destroy(&run->response);
}

/* A regenerate of `section` (lanes: one word) from the plan of `first`. */
static UrsatzStatus regenerate(cJSON *piece, unsigned seed, const Run *first, const char *section, const char *lane, Run *run) {
    cJSON *from = cJSON_Parse(first->response.plan_json);
    cJSON *edit = cJSON_CreateObject();
    cJSON *lanes = cJSON_CreateArray();
    assert(from && edit && lanes && cJSON_AddStringToObject(edit, "section", section) && cJSON_AddItemToArray(lanes, cJSON_CreateString(lane)));
    assert(cJSON_AddItemToObject(edit, "lanes", lanes));
    return compose(piece, seed, false, from, edit, run);
}

/* --- reading a plan -------------------------------------------------------------------------------- */

typedef struct {
    double on, end;
    int midi, voice;
} Note;

#define MAX_NOTES 16384

static double rational(const cJSON *r) { return member(r, "num")->valuedouble / member(r, "den")->valuedouble; }

static int by_time(const void *a, const void *b) {
    const Note *x = a, *y = b;
    if (fabs(x->on - y->on) > 1e-9) {
        return x->on < y->on ? -1 : 1;
    }
    if (fabs(x->end - y->end) > 1e-9) {
        return x->end < y->end ? -1 : 1;
    }
    return x->midi != y->midi ? (x->midi < y->midi ? -1 : 1) : (x->voice < y->voice ? -1 : x->voice > y->voice);
}

/* The notes of the plan's array ("melody" or "texture") in the lane and the voices `low` to `high` (-1: any), by onset. */
static size_t notes_of(const cJSON *plan, const char *array, const char *lane, int low, int high, Note *out) {
    size_t count = 0;
    const cJSON *span;
    cJSON_ArrayForEach(span, member(plan, array)) {
        const cJSON *composer = member(span, "composer");
        int voice = member(composer, "voice")->valueint;
        if (strcmp(member(composer, "lane")->valuestring, lane) != 0 || (low >= 0 && (voice < low || voice > high))) {
            continue;
        }
        double start = rational(member(member(span, "span"), "start"));
        const cJSON *note;
        cJSON_ArrayForEach(note, member(member(composer, "payload"), "notes")) {
            assert(count < MAX_NOTES);
            double on = start + rational(member(note, "offset"));
            out[count++] = (Note){on, on + rational(member(note, "duration")), member(note, "midi_pitch")->valueint, voice};
        }
    }
    qsort(out, count, sizeof *out, by_time);
    return count;
}

static bool same_notes(const Note *a, size_t a_count, const Note *b, size_t b_count) {
    if (a_count != b_count) {
        return false;
    }
    for (size_t i = 0; i < a_count; i++) {
        if (fabs(a[i].on - b[i].on) > 1e-9 || fabs(a[i].end - b[i].end) > 1e-9 || a[i].midi != b[i].midi || a[i].voice != b[i].voice) {
            return false;
        }
    }
    return true;
}

/* The notes that start in [from, to) kept, in place. */
static size_t within(Note *notes, size_t count, double from, double to) {
    size_t kept = 0;
    for (size_t i = 0; i < count; i++) {
        if (notes[i].on >= from - 1e-9 && notes[i].on < to - 1e-9) {
            notes[kept++] = notes[i];
        }
    }
    return kept;
}

typedef struct {
    char id[24];
    bool intro_or_body, transition;
    double begin, end;
} Section;

#define MAX_SECTIONS 16

/* The sections of the plan's form, not the seam or the material. */
static size_t sections_of(const cJSON *plan, Section *out) {
    size_t count = 0;
    const cJSON *child;
    cJSON_ArrayForEach(child, member(member(plan, "form"), "children")) {
        const cJSON *section = member(member(child, "composer"), "section");
        const char *role = member(section, "role") ? member(section, "role")->valuestring : "";
        if (strcmp(member(child, "kind")->valuestring, "section") != 0 || strcmp(role, "material") == 0 || strcmp(role, "seam") == 0) {
            continue;
        }
        assert(count < MAX_SECTIONS);
        const cJSON *function = member(section, "function");
        snprintf(out[count].id, sizeof out[count].id, "%s", member(child, "label")->valuestring);
        out[count].intro_or_body = strcmp(role, "intro") == 0 || strcmp(role, "body") == 0;
        out[count].transition = function && strcmp(function->valuestring, "transition") == 0;
        out[count].begin = rational(member(member(child, "span"), "start"));
        out[count].end = rational(member(member(child, "span"), "end"));
        count++;
    }
    return count;
}

static bool in_sections(const Section *sections, size_t count, double time) {
    for (size_t i = 0; i < count; i++) {
        if (time >= sections[i].begin - 1e-9 && time < sections[i].end - 1e-9) {
            return true;
        }
    }
    return false;
}

static int tonic_class(const char *name) {
    static const int LETTER[] = {9, 11, 0, 2, 4, 5, 7}; /* A to G */
    assert(name[0] >= 'A' && name[0] <= 'G');
    int pc = LETTER[name[0] - 'A'];
    for (const char *c = name + 1; *c; c++) {
        pc += *c == '#' ? 1 : *c == 'b' ? -1 : 0;
    }
    return (pc + 12) % 12;
}

/* Whether the pitch is in the material of the key the plan has at the time (the minor with its raised sixth and seventh); a material it does not know takes every pitch. */
static bool in_key(const cJSON *plan, double time, int midi) {
    static const struct {
        const char *name;
        bool degrees[12];
    } SCALES[] = {
        {"major", {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1}},    {"minor", {1, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1}},    {"dorian", {1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0}},
        {"mixolydian", {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0}}, {"lydian", {1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1}}, {"aeolian", {1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0}},
        {"phrygian", {1, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0}},
    };
    const cJSON *region;
    cJSON_ArrayForEach(region, member(plan, "regions")) {
        const cJSON *span = member(region, "span");
        if (time < rational(member(span, "start")) - 1e-9 || time >= rational(member(span, "end")) - 1e-9) {
            continue;
        }
        const cJSON *payload = member(member(region, "composer"), "payload");
        const char *material = member(payload, "material")->valuestring;
        int degree = ((midi - tonic_class(member(payload, "tonic")->valuestring)) % 12 + 12) % 12;
        for (size_t i = 0; i < sizeof SCALES / sizeof SCALES[0]; i++) {
            if (strstr(material, SCALES[i].name)) {
                return SCALES[i].degrees[degree];
            }
        }
        return true;
    }
    return true;
}

static bool sounds_at(const Note *notes, size_t count, double time) {
    for (size_t i = 0; i < count; i++) {
        if (notes[i].on <= time + 1e-9 && time < notes[i].end - 1e-9) {
            return true;
        }
    }
    return false;
}

/* The bar of the plan's meter in whole notes. */
static double bar_of(const cJSON *plan) {
    const cJSON *meter = member(member(member(member(member(plan, "meter"), "spans")->child, "composer"), "payload"), "beats_per_bar");
    const cJSON *unit = member(member(member(member(member(plan, "meter"), "spans")->child, "composer"), "payload"), "beat_unit");
    return meter->valuedouble / unit->valuedouble;
}

/* Whether the loop and ending versions have the same lines (inner voices 11 to 48) in the intro and the body (before the loop's turnaround). */
static bool ending_same(const cJSON *loop, const cJSON *ending) {
    static Note a[MAX_NOTES], b[MAX_NOTES];
    Section sections[MAX_SECTIONS];
    size_t count = sections_of(loop, sections);
    double end = 0;
    for (size_t i = 0; i < count; i++) {
        end = sections[i].intro_or_body && sections[i].end > end ? sections[i].end : end;
    }
    if (!ending) {
        return false;
    }
    size_t a_count = within(a, notes_of(loop, "texture", "inner_voice", 11, 48, a), 0, end);
    size_t b_count = within(b, notes_of(ending, "texture", "inner_voice", 11, 48, b), 0, end);
    return same_notes(a, a_count, b, b_count);
}

/* --- the lines of a composed loop -------------------------------------------------------------------- */

typedef struct {
    size_t melody_notes, harmony_notes, counter_notes, layer_notes, outside, sections, counter_sections, drum_bars, drum_covered;
    double cover;
    bool melody_same, bass_same, harmony_in_key, transition_in_key, ending_same;
} Measure;

/* Measures the lines of `with` (a loop plan composed with lines) against `without` (the same request without) and the ending version. */
static Measure measure(const cJSON *with, const cJSON *without, const cJSON *ending, Kind kind) {
    static Note harmony[MAX_NOTES], counter[MAX_NOTES], drums[MAX_NOTES], layers[MAX_NOTES], melody[MAX_NOTES];
    Section sections[MAX_SECTIONS];
    Measure m = {0};
    size_t count = sections_of(with, sections);
    m.sections = count;

    size_t melody_count = notes_of(with, "melody", "melody", -1, 0, melody);
    size_t kept = 0;
    for (size_t i = 0; i < melody_count; i++) {
        if (in_sections(sections, count, melody[i].on)) {
            melody[kept++] = melody[i];
        }
    }
    melody_count = kept;
    m.melody_notes = melody_count;
    {
        size_t ka = 0, kb = 0;
        static Note ta[MAX_NOTES], tb[MAX_NOTES];
        size_t na = notes_of(with, "melody", "melody", -1, 0, ta), nb = notes_of(without, "melody", "melody", -1, 0, tb);
        for (size_t i = 0; i < na; i++) {
            ta[ka] = ta[i];
            ka += in_sections(sections, count, ta[i].on) ? 1 : 0;
        }
        for (size_t i = 0; i < nb; i++) {
            tb[kb] = tb[i];
            kb += in_sections(sections, count, tb[i].on) ? 1 : 0;
        }
        m.melody_same = same_notes(ta, ka, tb, kb);
        size_t ba = notes_of(with, "texture", "bass", -1, 0, ta), bb = notes_of(without, "texture", "bass", -1, 0, tb);
        ka = kb = 0;
        for (size_t i = 0; i < ba; i++) {
            ta[ka] = ta[i];
            ka += in_sections(sections, count, ta[i].on) ? 1 : 0;
        }
        for (size_t i = 0; i < bb; i++) {
            tb[kb] = tb[i];
            kb += in_sections(sections, count, tb[i].on) ? 1 : 0;
        }
        m.bass_same = same_notes(ta, ka, tb, kb);
    }

    size_t harmony_count = notes_of(with, "texture", "inner_voice", 31, 31, harmony);
    size_t counter_count = notes_of(with, "texture", "inner_voice", 32, 32, counter);
    size_t drum_count = notes_of(with, "texture", "inner_voice", 41, 48, drums);
    size_t layer_count = 0;
    static const int LAYER_RANGES[][2] = {{1, 8}, {11, 18}, {21, 28}};
    for (size_t r = 0; r < 3; r++) {
        layer_count += notes_of(with, "texture", "inner_voice", LAYER_RANGES[r][0], LAYER_RANGES[r][1], layers + layer_count);
    }
    m.harmony_notes = harmony_count;
    m.counter_notes = counter_count;
    m.layer_notes = layer_count;

    size_t under = 0;
    for (size_t i = 0; i < melody_count; i++) {
        under += sounds_at(harmony, harmony_count, melody[i].on) ? 1 : 0;
    }
    m.cover = melody_count > 0 ? (double)under / (double)melody_count : 0;
    m.harmony_in_key = harmony_count > 0;
    m.transition_in_key = true;
    for (size_t i = 0; i < harmony_count; i++) {
        bool ok = in_key(with, harmony[i].on, harmony[i].midi);
        m.harmony_in_key = m.harmony_in_key && ok;
        for (size_t s = 0; s < count; s++) {
            if (sections[s].transition && harmony[i].on >= (sections[s].begin + sections[s].end) / 2 - 1e-9 && harmony[i].on < sections[s].end - 1e-9) {
                m.transition_in_key = m.transition_in_key && ok;
            }
        }
    }
    for (size_t s = 0; s < count; s++) {
        for (size_t i = 0; i < counter_count; i++) {
            if (counter[i].on >= sections[s].begin - 1e-9 && counter[i].on < sections[s].end - 1e-9) {
                m.counter_sections++;
                break;
            }
        }
    }
    if (kind == HD) {
        double bar = bar_of(with);
        for (size_t s = 0; s < count; s++) {
            for (double t = sections[s].begin; t + bar <= sections[s].end + 1e-9; t += bar) {
                m.drum_bars++;
                for (size_t i = 0; i < drum_count; i++) {
                    if (drums[i].on >= t - 1e-9 && drums[i].on < t + bar - 1e-9) {
                        m.drum_covered++;
                        break;
                    }
                }
            }
        }
    }
    for (size_t i = 0; i < harmony_count; i++) {
        m.outside += in_sections(sections, count, harmony[i].on) ? 0 : 1;
    }
    for (size_t i = 0; i < counter_count; i++) {
        m.outside += in_sections(sections, count, counter[i].on) ? 0 : 1;
    }
    for (size_t i = 0; i < drum_count; i++) {
        m.outside += in_sections(sections, count, drums[i].on) ? 0 : 1;
    }
    m.ending_same = ending_same(with, ending);
    return m;
}

/* The checks of one composed case of the lines part. */
static void check_lines(const Measure *m, Kind kind) {
    SWEEP_CHECK(m->melody_same);
    SWEEP_CHECK(kind != HD || m->bass_same);
    SWEEP_CHECK(m->melody_notes > 0 && m->cover >= 0.90);
    SWEEP_CHECK(m->harmony_in_key && m->transition_in_key);
    SWEEP_CHECK(kind != HD || (m->drum_bars > 0 && m->drum_covered == m->drum_bars));
    SWEEP_CHECK(kind != CL || (m->counter_sections == m->sections && m->sections > 0));
    SWEEP_CHECK(kind != CL || m->layer_notes > 0);
    SWEEP_CHECK(m->outside == 0);
    SWEEP_CHECK(m->ending_same);
}

typedef struct {
    int cases, composed, melody_same, bass_same, ending_same, harmony_in_key, counter_in_all, drums_in_all, layered;
    double worst_cover, mean_cover;
    size_t least_layers, drum_bars;
} Totals;

static void add_totals(Totals *totals, const Measure *m, Kind kind) {
    totals->melody_same += m->melody_same;
    totals->bass_same += kind == HD ? m->bass_same : 0;
    totals->ending_same += m->ending_same;
    totals->harmony_in_key += m->harmony_in_key && m->transition_in_key;
    totals->counter_in_all += kind == CL && m->counter_sections == m->sections;
    totals->drums_in_all += kind == HD && m->drum_bars > 0 && m->drum_covered == m->drum_bars;
    totals->drum_bars += m->drum_bars;
    totals->layered += kind == CL && m->layer_notes > 0;
    if (kind == CL && (totals->least_layers == 0 || m->layer_notes < totals->least_layers)) {
        totals->least_layers = m->layer_notes;
    }
    totals->worst_cover = totals->cases == 1 || m->cover < totals->worst_cover ? m->cover : totals->worst_cover;
    totals->mean_cover += m->cover;
}

/* One loop with `kind` lines at the seed: composed with and without them, measured and checked. */
static void lines_case(const char *loop, Kind kind, unsigned seed, Totals *totals) {
    Run with, without;
    g_case = loop;
    g_seed = seed;
    totals->cases++;
    UrsatzStatus status = compose(piece_request(loop, kind, true), seed, false, NULL, NULL, &with);
    SWEEP_CHECK(status == URSATZ_OK);
    if (status != URSATZ_OK) {
        return;
    }
    status = compose(piece_request(loop, kind, false), seed, false, NULL, NULL, &without);
    SWEEP_CHECK(status == URSATZ_OK);
    if (status == URSATZ_OK) {
        totals->composed++;
        Measure m = measure(with.loop, without.loop, with.ending, kind);
        check_lines(&m, kind);
        add_totals(totals, &m, kind);
        if (MEASURE) {
            printf("%-28s %s seed %u: cover %.3f, harmony %zu, counter %zu/%zu sections, drums %zu/%zu bars, layers %zu, outside %zu\n", loop, kind == HD ? "hd" : "cl", seed,
                   m.cover, m.harmony_notes, m.counter_sections, m.sections, m.drum_covered, m.drum_bars, m.layer_notes, m.outside);
        }
        run_destroy(&without);
    }
    run_destroy(&with);
}

static void sweep_lines(void) {
    Totals hd = {0}, cl = {0};
    for (size_t i = 0; i < LOOP_COUNT; i++) {
        for (unsigned seed = 1; seed <= 5; seed++) {
            lines_case(LOOPS[i], HD, seed, &hd);
            lines_case(LOOPS[i], CL, seed, &cl);
        }
    }
    int composed = hd.composed + cl.composed;
    printf("lines: %d of %d compose; melody equal in %d, bass equal in %d of %d hd; voice 31 under the melody: worst %.3f, mean %.3f; harmony in key in %d; drums in every bar in %d of %d hd (%zu bars);\n"
           "       counter-melody in every section in %d of %d cl; layers wrote notes in %d of %d (least %zu); the ending's lines equal in %d\n",
           composed, hd.cases + cl.cases, hd.melody_same + cl.melody_same, hd.bass_same, hd.cases, hd.worst_cover < cl.worst_cover ? hd.worst_cover : cl.worst_cover,
           (hd.mean_cover + cl.mean_cover) / (double)(hd.cases + cl.cases), hd.harmony_in_key + cl.harmony_in_key, hd.drums_in_all, hd.cases, hd.drum_bars,
           cl.counter_in_all, cl.cases, cl.layered, cl.cases, cl.least_layers, hd.ending_same + cl.ending_same);
    g_case = "lines";
    g_seed = 0;
    SWEEP_CHECK(composed == 100 && hd.cases + cl.cases == 100);
    SWEEP_CHECK(hd.melody_same + cl.melody_same == 100 && hd.bass_same == hd.cases && hd.ending_same + cl.ending_same == 100);
}

/* --- regenerate ------------------------------------------------------------------------------------- */

static const struct {
    const char *loop, *section;
} REGENERATED[] = {{"knight-example", "c"}, {"tritone-chromatic", "c"}, {"minor-tritone-chromatic-3-4", "c"}, {"loop-and-ending", "a"}};

static bool lines_outside(const cJSON *a_plan, const cJSON *b_plan, double begin, double end) {
    static Note a[MAX_NOTES], b[MAX_NOTES], c[MAX_NOTES], d[MAX_NOTES];
    static const int RANGES[][2] = {{11, 28}, {31, 32}, {41, 48}};
    for (size_t r = 0; r < 3; r++) {
        size_t ac = notes_of(a_plan, "texture", "inner_voice", RANGES[r][0], RANGES[r][1], a);
        size_t bc = notes_of(b_plan, "texture", "inner_voice", RANGES[r][0], RANGES[r][1], b);
        size_t ak = 0, bk = 0;
        for (size_t i = 0; i < ac; i++) {
            c[ak] = a[i];
            ak += a[i].on < begin - 1e-9 || a[i].on >= end - 1e-9 ? 1 : 0;
        }
        for (size_t i = 0; i < bc; i++) {
            d[bk] = b[i];
            bk += b[i].on < begin - 1e-9 || b[i].on >= end - 1e-9 ? 1 : 0;
        }
        if (!same_notes(c, ak, d, bk)) {
            return false;
        }
    }
    return true;
}

static void sweep_regenerate(void) {
    static Note melody[MAX_NOTES], harmony[MAX_NOTES], drums[MAX_NOTES];
    int cases = 0, composed = 0, others_same = 0, ending_equal = 0, drums_full = 0, drum_cases = 0;
    double worst = 2.0;
    for (size_t c = 0; c < sizeof REGENERATED / sizeof REGENERATED[0]; c++) {
        for (Kind kind = HD; kind <= HC; kind++) {
            for (unsigned seed = 1; seed <= 3; seed++) {
                g_case = REGENERATED[c].loop;
                g_seed = seed;
                Run first;
                UrsatzStatus status = compose(piece_request(REGENERATED[c].loop, kind, true), seed, false, NULL, NULL, &first);
                SWEEP_CHECK(status == URSATZ_OK);
                if (status != URSATZ_OK) {
                    cases += 2;
                    continue;
                }
                for (int lane = 0; lane < 2; lane++) {
                    cases++;
                    Run second;
                    status = regenerate(piece_request(REGENERATED[c].loop, kind, true), seed + 100, &first, REGENERATED[c].section, lane == 0 ? "all" : "melody", &second);
                    SWEEP_CHECK(status == URSATZ_OK);
                    if (status != URSATZ_OK) {
                        continue;
                    }
                    composed++;
                    Section sections[MAX_SECTIONS];
                    size_t count = sections_of(second.loop, sections);
                    double begin = -1, end = -1;
                    for (size_t s = 0; s < count; s++) {
                        if (strcmp(sections[s].id, REGENERATED[c].section) == 0) {
                            begin = sections[s].begin;
                            end = sections[s].end;
                        }
                    }
                    SWEEP_CHECK(end > begin);
                    bool outside = lines_outside(first.loop, second.loop, begin, end);
                    SWEEP_CHECK(outside);
                    others_same += outside;
                    size_t mc = within(melody, notes_of(second.loop, "melody", "melody", -1, 0, melody), begin, end);
                    size_t hc = notes_of(second.loop, "texture", "inner_voice", 31, 31, harmony);
                    size_t under = 0;
                    for (size_t i = 0; i < mc; i++) {
                        under += sounds_at(harmony, hc, melody[i].on) ? 1 : 0;
                    }
                    double cover = mc > 0 ? (double)under / (double)mc : 0;
                    worst = cover < worst ? cover : worst;
                    SWEEP_CHECK(mc > 0 && cover >= 0.90);
                    bool full = true;
                    if (kind == HD) {
                        double bar = bar_of(second.loop);
                        size_t dc = notes_of(second.loop, "texture", "inner_voice", 41, 48, drums);
                        for (double t = begin; t + bar <= end + 1e-9; t += bar) {
                            bool any = false;
                            for (size_t i = 0; i < dc; i++) {
                                any = any || (drums[i].on >= t - 1e-9 && drums[i].on < t + bar - 1e-9);
                            }
                            full = full && any;
                        }
                        SWEEP_CHECK(full);
                        drum_cases++;
                        drums_full += full;
                    }
                    bool same = ending_same(second.loop, second.ending);
                    SWEEP_CHECK(same);
                    ending_equal += same;
                    if (MEASURE) {
                        printf("%-28s %s seed %u regenerate %s lane %s: others same %d, cover %.3f, ending same %d\n", REGENERATED[c].loop, kind == HD ? "hd" : "hc", seed,
                               REGENERATED[c].section, lane == 0 ? "all" : "melody", outside, cover, same);
                    }
                    run_destroy(&second);
                }
                run_destroy(&first);
            }
        }
    }
    /* Layers replace the accompaniment, so a section with layers cannot be written again. */
    g_case = "loop-and-ending";
    g_seed = 1;
    Run layered, refused;
    SWEEP_CHECK(compose(piece_request("loop-and-ending", CL, true), 1, false, NULL, NULL, &layered) == URSATZ_OK);
    UrsatzStatus status = regenerate(piece_request("loop-and-ending", CL, true), 101, &layered, "a", "all", &refused);
    SWEEP_CHECK(status == URSATZ_ERR_UNSATISFIABLE && strcmp(refused.response.error.message, REFUSAL) == 0);
    run_destroy(&refused);
    run_destroy(&layered);
    printf("regenerate: %d of %d compose; the other lines equal in %d; harmony under the section's melody: worst %.3f; drums in every bar in %d of %d hd; the ending's lines equal in %d;\n"
           "            a regenerate with layers refused\n",
           composed, cases, others_same, worst, drums_full, drum_cases, ending_equal);
    g_case = "regenerate";
    g_seed = 0;
    SWEEP_CHECK(cases == 48 && composed == 48 && others_same == 48 && ending_equal == 48);
}

/* --- passes ----------------------------------------------------------------------------------------- */

#define WHOLE_TICKS 1920ul /* the MIDI file's ticks in a whole note, as test_loop_passes reads it */

typedef struct {
    long loop_start, loop_end; /* -1 for none */
    unsigned long last;        /* the last note-on tick */
} Midi;

static unsigned long vlq(const unsigned char *data, size_t *at) {
    unsigned long value = 0;
    unsigned char byte;
    do {
        byte = data[(*at)++];
        value = (value << 7) | (byte & 0x7Fu);
    } while (byte & 0x80u);
    return value;
}

/* The loop markers and the last note-on of the MIDI file. */
static Midi read_midi(const unsigned char *data, size_t size) {
    Midi out = {-1, -1, 0};
    assert(size > 14 && memcmp(data, "MThd", 4) == 0);
    size_t at = 14;
    while (at + 8 <= size) {
        assert(memcmp(data + at, "MTrk", 4) == 0);
        size_t length = ((size_t)data[at + 4] << 24) | ((size_t)data[at + 5] << 16) | ((size_t)data[at + 6] << 8) | data[at + 7];
        size_t end = at + 8 + length;
        at += 8;
        unsigned long tick = 0;
        unsigned char running = 0;
        while (at < end) {
            tick += vlq(data, &at);
            unsigned char status = data[at];
            if (status == 0xFF) {
                at++;
                unsigned char type = data[at++];
                unsigned long meta = vlq(data, &at);
                if (type == 0x06 && meta == 9 && memcmp(data + at, "loopStart", 9) == 0) {
                    out.loop_start = (long)tick;
                } else if (type == 0x06 && meta == 7 && memcmp(data + at, "loopEnd", 7) == 0) {
                    out.loop_end = (long)tick;
                }
                at += meta;
                continue;
            }
            if (status & 0x80u) {
                running = status;
                at++;
            } else {
                status = running;
            }
            if ((status & 0xF0u) == 0xC0u || (status & 0xF0u) == 0xD0u) {
                at++;
            } else {
                int velocity = data[at + 1];
                at += 2;
                if ((status & 0xF0u) == 0x90u && velocity > 0 && tick > out.last) {
                    out.last = tick;
                }
            }
        }
    }
    return out;
}

/* A response's loop (a time such as "42/1", in whole notes). */
static double time_of(const cJSON *loop, const char *name) {
    long num = 0, den = 1;
    const cJSON *text = member(loop, name);
    assert(cJSON_IsString(text) && sscanf(text->valuestring, "%ld/%ld", &num, &den) >= 1);
    return (double)num / (double)den;
}

static double intensity_of(const cJSON *row) {
    const cJSON *value = member(row, "intensity");
    if (!cJSON_IsObject(value)) {
        return NAN;
    }
    return member(value, "numerator")->valuedouble / member(value, "denominator")->valuedouble;
}

typedef struct {
    int cases, holds, spans, shapes;
} PassTotals;

/* One loop with `hd` at seed 1 and passes of `count` with `energy` (and `peak` when it is above 0): `base_start` and `base_length` are the loop's own, without passes. */
static void passes_case(const char *loop, int count, const char *energy, int peak, double base_start, double base_length, PassTotals *totals) {
    char name[96];
    snprintf(name, sizeof name, "%s passes %d %s%d", loop, count, energy, peak);
    g_case = name;
    g_seed = 1;
    cJSON *piece = piece_request(loop, HD, true);
    cJSON *passes = cJSON_CreateObject();
    assert(passes && cJSON_AddNumberToObject(passes, "count", count) && cJSON_AddStringToObject(passes, "energy", energy));
    if (peak > 0) {
        assert(cJSON_AddNumberToObject(passes, "peak", peak));
    }
    assert(cJSON_AddItemToObject(piece, "passes", passes));
    Run run;
    totals->cases++;
    UrsatzStatus status = compose(piece, 1, true, NULL, NULL, &run);
    SWEEP_CHECK(status == URSATZ_OK);
    if (status != URSATZ_OK) {
        return;
    }
    const cJSON *response = member(run.document, "passes");
    SWEEP_CHECK(cJSON_IsObject(response));
    bool holds = cJSON_IsObject(response) && cJSON_IsTrue(member(response, "holds"));
    SWEEP_CHECK(holds);
    totals->holds += holds;

    /* the loop is the intro and count times the loop's length, in the response and in the MIDI file's markers */
    const cJSON *loop_member = member(run.document, "loop");
    if (!loop_member) {
        loop_member = member(member(run.document, "summary"), "loop");
    }
    bool spans = false;
    if (loop_member) {
        double start = time_of(loop_member, "start"), end = time_of(loop_member, "end");
        spans = fabs(start - base_start) < 1e-9 && fabs(end - (base_start + count * base_length)) < 1e-9;
        Midi midi = read_midi(run.response.midi, run.response.midi_size);
        spans = spans && midi.loop_start == (long)(base_start * WHOLE_TICKS + 0.5) && midi.loop_end == (long)((base_start + count * base_length) * WHOLE_TICKS + 0.5) &&
                midi.last < (unsigned long)(midi.loop_end);
    }
    SWEEP_CHECK(spans);
    totals->spans += spans;

    /* the intensity rows as the energy says */
    const cJSON *rows = cJSON_IsObject(response) ? member(response, "rows") : NULL;
    bool shape = cJSON_GetArraySize(rows) == count;
    for (int i = 0; shape && i < count; i++) {
        shape = !isnan(intensity_of(cJSON_GetArrayItem(rows, i)));
    }
    for (int i = 1; shape && i < count; i++) {
        double before = intensity_of(cJSON_GetArrayItem(rows, i - 1)), now = intensity_of(cJSON_GetArrayItem(rows, i));
        if (strcmp(energy, "rise") == 0) {
            shape = now > before + 1e-9;
        } else if (strcmp(energy, "fall") == 0) {
            shape = now < before - 1e-9;
        } else if (strcmp(energy, "hold") == 0) {
            shape = fabs(now - before) < 1e-9;
        }
    }
    if (shape && strcmp(energy, "peak") == 0) {
        for (int i = 0; i < count; i++) {
            shape = shape && (i == peak - 1 || intensity_of(cJSON_GetArrayItem(rows, peak - 1)) > intensity_of(cJSON_GetArrayItem(rows, i)) + 1e-9);
        }
    }
    SWEEP_CHECK(shape);
    totals->shapes += shape;
    if (MEASURE) {
        printf("%-44s holds %d, spans %d, shape %d, intensities", name, holds, spans, shape);
        for (int i = 0; rows && i < cJSON_GetArraySize(rows); i++) {
            printf(" %.3f", intensity_of(cJSON_GetArrayItem(rows, i)));
        }
        printf("\n");
    }
    run_destroy(&run);
}

static void sweep_passes(void) {
    PassTotals totals = {0};
    for (size_t i = 0; i < LOOP_COUNT; i++) {
        g_case = LOOPS[i];
        g_seed = 1;
        Run base;
        SWEEP_CHECK(compose(piece_request(LOOPS[i], HD, true), 1, true, NULL, NULL, &base) == URSATZ_OK);
        const cJSON *loop = member(base.document, "loop") ? member(base.document, "loop") : member(member(base.document, "summary"), "loop");
        SWEEP_CHECK(loop != NULL);
        double start = time_of(loop, "start"), length = time_of(loop, "end") - start;
        run_destroy(&base);
        for (int count = 2; count <= 4; count++) {
            static const char *ENERGIES[] = {"rise", "fall", "hold"};
            for (size_t e = 0; e < 3; e++) {
                passes_case(LOOPS[i], count, ENERGIES[e], 0, start, length, &totals);
            }
            if (count >= 3) {
                passes_case(LOOPS[i], count, "peak", count == 3 ? 2 : 3, start, length, &totals);
            }
        }
    }
    printf("passes: %d shapes: holds in %d; the loop and its markers span the passes in %d; the intensity rows are as the energy says in %d\n", totals.cases, totals.holds,
           totals.spans, totals.shapes);
    g_case = "passes";
    g_seed = 0;
    SWEEP_CHECK(totals.cases == 110 && totals.holds == 110 && totals.spans == 110 && totals.shapes == 110);
}

/* --- smoke ------------------------------------------------------------------------------------------ */

static void smoke(void) {
    g_case = "knight-example";
    g_seed = 1;
    cJSON *piece = piece_request("knight-example", HD, true);
    cJSON *passes = cJSON_CreateObject();
    assert(passes && cJSON_AddNumberToObject(passes, "count", 3) && cJSON_AddStringToObject(passes, "energy", "rise") && cJSON_AddItemToObject(piece, "passes", passes));
    Run with, without;
    SWEEP_CHECK(compose(piece, 1, false, NULL, NULL, &with) == URSATZ_OK);
    SWEEP_CHECK(compose(piece_request("knight-example", HD, false), 1, false, NULL, NULL, &without) == URSATZ_OK);
    SWEEP_CHECK(cJSON_IsTrue(member(member(with.document, "passes"), "holds")));
    Measure m = measure(with.loop, without.loop, with.ending, HD);
    check_lines(&m, HD);
    printf("smoke: cover %.3f, drums %zu of %zu bars, holds\n", m.cover, m.drum_covered, m.drum_bars);
    run_destroy(&with);
    run_destroy(&without);
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "measure";
    MEASURE = strcmp(mode, "measure") == 0;
    bool all = MEASURE;
    if (strcmp(mode, "smoke") == 0) {
        smoke();
    }
    if (all || strcmp(mode, "lines") == 0) {
        sweep_lines();
    }
    if (all || strcmp(mode, "regenerate") == 0) {
        sweep_regenerate();
    }
    if (all || strcmp(mode, "passes") == 0) {
        sweep_passes();
    }
    if (g_failures > 0) {
        printf("test_loop_sweep: %d checks failed\n", g_failures);
        return 1;
    }
    printf("test_loop_sweep: ok\n");
    return 0;
}
