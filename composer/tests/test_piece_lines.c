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
 * The lines of a piece (R-840, docs/lines.md, API 4.17), on the game loops of fixtures/loop (the prototype's cases of phases/P76-measure, without lines):
 *   - the knight loop with harmony below, breaking at the cadences, and the rock beat, at seed 1: it composes; composed again without `lines` its melody and bass are
 *     those with lines, its response has no `lines` member and its plan no lines table; the response's `lines.harmony.notes` is above 0; voice 31 sounds under 90 % of
 *     the melody notes of the sections at least; each of its notes is in the material of its key (the minor's raised sixth and seventh allowed) and those of the second
 *     half of the transition `t` are in the target key; the drums sound in every bar of the sections and not in the seam; the ending version's lines of the sections
 *     are the loop's;
 *   - the tritone loop with the same lines composes and reports its harmony;
 *   - the loop and ending case with layers: the lines table has the same rows in both versions, one a voice, and the layers write notes;
 *   - a rounded binary with the same lines and a minuet in 3/4 with the triple backbeat compose, and the plan the performance made has the lines table;
 *   - a regenerate of section `c` of the knight loop (every lane, seed 101) composes, the other sections' lines are as they were and `c` has harmony and drums
 *     in its 8 bars; a regenerate of the loop with layers is refused with R-840's text; so are the variations of a request with lines.
 */

#define FIXTURE(name) COMPOSER_FIXTURE_DIR "/" name

#define LINES_HD \
    "{\"harmony\": {\"side\": \"below\", \"break\": [\"cadence\"]}, \"drums\": {\"groove\": \"omt.pattern.rock-beat\"}}"
#define LINES_CL \
    "{\"harmony\": {\"side\": \"above\"}, \"counter_melody\": {\"side\": \"below\"}, " \
    "\"layers\": [\"michelle.pattern.octave-pulse\", \"michelle.pattern.arpeggio-eight\"]}"
#define LINES_MINUET "{\"harmony\": {\"side\": \"below\"}, \"drums\": {\"groove\": \"omt.pattern.triple-backbeat\"}}"
#define REFUSAL \
    "layers replace the accompaniment, so a section with layers cannot be written again: compose the piece again, or take the layers out first"

/* --- requests ------------------------------------------------------------------------------------- */

/* A piece request from a fixture of fixtures/loop with `lines` (a JSON text, or NULL for none) and the member `accompaniment` (a pattern name, or NULL as the fixture has). */
static cJSON *piece_request(const char *fixture, const char *lines, const char *accompaniment) {
    char path[256];
    snprintf(path, sizeof path, FIXTURE("loop/%s.json"), fixture);
    char *text = test_must_read_file(path, NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    assert(request);
    if (accompaniment) {
        cJSON *item = cJSON_CreateObject();
        assert(item && cJSON_AddStringToObject(item, "pattern", accompaniment));
        cJSON_DeleteItemFromObjectCaseSensitive(request, "accompaniment");
        assert(cJSON_AddItemToObject(request, "accompaniment", item));
    }
    if (lines) {
        cJSON *parsed = cJSON_Parse(lines);
        assert(parsed && cJSON_AddItemToObject(request, "lines", parsed));
    }
    return request;
}

/* {"request": piece, "seed": seed}: the piece request is taken. */
static cJSON *api_request(cJSON *piece, unsigned seed) {
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", seed));
    return request;
}

static char *print(cJSON *request) {
    char *printed = cJSON_PrintUnformatted(request);
    assert(printed);
    cJSON_Delete(request);
    return printed;
}

/* One composed piece: the response document and the plans of its versions. */
typedef struct {
    ComposerResponse response;
    cJSON *document;
    cJSON *loop;   /* the first version's plan */
    cJSON *ending; /* the second's, NULL when the form has none */
} Run;

static UrsatzStatus run_printed(const char *printed, Run *run) {
    memset(run, 0, sizeof *run);
    UrsatzStatus status = composer_api_piece(test_context(), printed, NULL, &run->response);
    if (status == URSATZ_OK) {
        run->document = cJSON_Parse(run->response.json);
        assert(run->document);
        const cJSON *plans = cJSON_GetObjectItemCaseSensitive(run->document, "plans");
        assert(cJSON_IsObject(plans) && plans->child);
        run->loop = plans->child;
        run->ending = plans->child->next;
    }
    return status;
}

static UrsatzStatus run_request(cJSON *request, Run *run) {
    char *printed = print(request);
    UrsatzStatus status = run_printed(printed, run);
    free(printed);
    return status;
}

static void run_ok(cJSON *request, Run *run) {
    UrsatzStatus status = run_request(request, run);
    if (status != URSATZ_OK) {
        fprintf(stderr, "piece: %s: %s (%s)\n", test_status_name(status), run->response.error.message, run->response.error.path);
    }
    assert(status == URSATZ_OK);
}

static void run_destroy(Run *run) {
    cJSON_Delete(run->document);
    composer_response_destroy(&run->response);
}

/* --- reading a plan -------------------------------------------------------------------------------- */

typedef struct {
    double on, end;
    int midi;
} Note;

#define MAX_NOTES 1024

static double rational(const cJSON *r) {
    return cJSON_GetObjectItemCaseSensitive(r, "num")->valuedouble / cJSON_GetObjectItemCaseSensitive(r, "den")->valuedouble;
}

/* The notes of a voice in the lane (the plan's "melody" or "texture" array) in the order the plan keeps them, from `from` to `to` (onsets). Returns the count. */
static size_t notes_of(const cJSON *plan, const char *array, int voice, double from, double to, Note *out) {
    size_t count = 0;
    const cJSON *span = NULL;
    cJSON_ArrayForEach(span, cJSON_GetObjectItemCaseSensitive(plan, array)) {
        const cJSON *composer = cJSON_GetObjectItemCaseSensitive(span, "composer");
        if ((int)cJSON_GetObjectItemCaseSensitive(composer, "voice")->valuedouble != voice) {
            continue;
        }
        const char *lane = cJSON_GetObjectItemCaseSensitive(composer, "lane")->valuestring;
        if (strcmp(array, "texture") == 0 && voice == 0 && strcmp(lane, "bass") != 0) {
            continue;
        }
        double start = rational(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(span, "span"), "start"));
        const cJSON *note = NULL;
        cJSON_ArrayForEach(note, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(composer, "payload"), "notes")) {
            double on = start + rational(cJSON_GetObjectItemCaseSensitive(note, "offset"));
            if (on < from - 1e-9 || on >= to - 1e-9) {
                continue;
            }
            assert(count < MAX_NOTES);
            out[count].on = on;
            out[count].end = on + rational(cJSON_GetObjectItemCaseSensitive(note, "duration"));
            out[count].midi = (int)cJSON_GetObjectItemCaseSensitive(note, "midi_pitch")->valuedouble;
            count++;
        }
    }
    return count;
}

static bool same_notes(const Note *a, size_t a_count, const Note *b, size_t b_count) {
    if (a_count != b_count) {
        return false;
    }
    for (size_t i = 0; i < a_count; i++) {
        if (fabs(a[i].on - b[i].on) > 1e-9 || fabs(a[i].end - b[i].end) > 1e-9 || a[i].midi != b[i].midi) {
            return false;
        }
    }
    return true;
}

static size_t melody(const cJSON *plan, double from, double to, Note *out) { return notes_of(plan, "melody", 0, from, to, out); }
static size_t bass(const cJSON *plan, double from, double to, Note *out) { return notes_of(plan, "texture", 0, from, to, out); }
static size_t inner(const cJSON *plan, int voice, double from, double to, Note *out) { return notes_of(plan, "texture", voice, from, to, out); }

static bool in_lines_table(const cJSON *plan, int voice) {
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(plan, "lines")) {
        if ((int)cJSON_GetObjectItemCaseSensitive(row, "voice")->valuedouble == voice) {
            return true;
        }
    }
    return false;
}

static size_t lines_rows(const cJSON *plan) { return (size_t)cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(plan, "lines")); }

/* --- the key of a time ------------------------------------------------------------------------------ */

static int tonic_class(const char *name) {
    static const int LETTER[] = {9, 11, 0, 2, 4, 5, 7}; /* A to G */
    assert(name[0] >= 'A' && name[0] <= 'G');
    int pc = LETTER[name[0] - 'A'];
    for (const char *c = name + 1; *c; c++) {
        pc += *c == '#' ? 1 : *c == 'b' ? -1 : 0;
    }
    return (pc + 12) % 12;
}

/* Whether the pitch is in the material of the key the plan has at the time: the major or the minor scale, the minor with its raised sixth and seventh. */
static bool in_key(const cJSON *plan, double time, int midi) {
    static const bool MAJOR[12] = {1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1};
    static const bool MINOR[12] = {1, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1};
    const cJSON *region = NULL;
    cJSON_ArrayForEach(region, cJSON_GetObjectItemCaseSensitive(plan, "regions")) {
        const cJSON *span = cJSON_GetObjectItemCaseSensitive(region, "span");
        if (time < rational(cJSON_GetObjectItemCaseSensitive(span, "start")) - 1e-9 || time >= rational(cJSON_GetObjectItemCaseSensitive(span, "end")) - 1e-9) {
            continue;
        }
        const cJSON *payload = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(region, "composer"), "payload");
        const char *material = cJSON_GetObjectItemCaseSensitive(payload, "material")->valuestring;
        int degree = ((midi - tonic_class(cJSON_GetObjectItemCaseSensitive(payload, "tonic")->valuestring)) % 12 + 12) % 12;
        return strstr(material, "minor") ? MINOR[degree] : MAJOR[degree];
    }
    return false;
}

/* --- the knight loop -------------------------------------------------------------------------------- */

#define SECTION_BARS 32.0 /* the bars of the knight loop's sections a to r; the seam is the bar after them */

static bool sounds_at(const Note *notes, size_t count, double time) {
    for (size_t i = 0; i < count; i++) {
        if (notes[i].on <= time + 1e-9 && time < notes[i].end - 1e-9) {
            return true;
        }
    }
    return false;
}

static bool starts_in(const cJSON *plan, const int *voices, size_t voice_count, double from, double to) {
    static Note notes[MAX_NOTES];
    for (size_t v = 0; v < voice_count; v++) {
        if (inner(plan, voices[v], from, to, notes) > 0) {
            return true;
        }
    }
    return false;
}

static void test_knight(void) {
    static const int DRUMS[] = {41, 42, 43, 44, 45};
    static Note a[MAX_NOTES], b[MAX_NOTES], harmony[MAX_NOTES];
    Run with, without;
    char *printed = print(api_request(piece_request("knight-example", LINES_HD, NULL), 1));
    assert(run_printed(printed, &with) == URSATZ_OK);
    test_write_text("api_piece_request_lines.json", printed); /* for test_api_schema */
    test_write_text("api_piece_response_lines.json", with.response.json);
    free(printed);
    run_ok(api_request(piece_request("knight-example", NULL, NULL), 1), &without);

    /* The melody and the bass are as without lines; the response and the plan say so. */
    assert(same_notes(a, melody(with.loop, 0, 1e9, a), b, melody(without.loop, 0, 1e9, b)));
    assert(same_notes(a, bass(with.loop, 0, 1e9, a), b, bass(without.loop, 0, 1e9, b)));
    assert(!cJSON_GetObjectItemCaseSensitive(without.document, "lines"));
    assert(!cJSON_GetObjectItemCaseSensitive(without.loop, "lines") || lines_rows(without.loop) == 0);
    const cJSON *lines = cJSON_GetObjectItemCaseSensitive(with.document, "lines");
    assert(cJSON_IsObject(lines));
    assert(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(lines, "harmony"), "notes")->valuedouble > 0);
    assert(in_lines_table(with.loop, 31));
    for (size_t i = 0; i < sizeof DRUMS / sizeof DRUMS[0]; i++) {
        assert(in_lines_table(with.loop, DRUMS[i]));
    }

    /* The harmony line sounds under the melody, in the key. */
    size_t melody_count = melody(with.loop, 0, SECTION_BARS, a);
    size_t harmony_count = inner(with.loop, 31, 0, 1e9, harmony);
    assert(melody_count > 0 && harmony_count > 0);
    size_t under = 0;
    for (size_t i = 0; i < melody_count; i++) {
        under += sounds_at(harmony, harmony_count, a[i].on) ? 1 : 0;
    }
    if (under * 10 < melody_count * 9) {
        fprintf(stderr, "harmony under %zu of %zu melody notes\n", under, melody_count);
    }
    assert(under * 10 >= melody_count * 9);
    size_t transition = 0;
    for (size_t i = 0; i < harmony_count; i++) {
        if (harmony[i].on >= SECTION_BARS) {
            continue;
        }
        if (!in_key(with.loop, harmony[i].on, harmony[i].midi)) {
            fprintf(stderr, "harmony note %d at %g is not in its key\n", harmony[i].midi, harmony[i].on);
        }
        assert(in_key(with.loop, harmony[i].on, harmony[i].midi));
        transition += harmony[i].on >= 18.0 && harmony[i].on < 20.0 ? 1 : 0; /* the second half of the transition t: bars 18 and 19, the key F# */
    }
    assert(transition > 0);

    /* The drums sound in every bar of the sections and not in the seam. */
    for (double bar = 0; bar < SECTION_BARS; bar += 1.0) {
        assert(starts_in(with.loop, DRUMS, 5, bar, bar + 1.0));
    }
    assert(!starts_in(with.loop, DRUMS, 5, SECTION_BARS, SECTION_BARS + 1.0));

    /* The ending version has the loop's lines in the sections it shares. */
    assert(with.ending);
    static Note c[MAX_NOTES], d[MAX_NOTES];
    for (int voice = 11; voice <= 48; voice++) {
        assert(same_notes(c, inner(with.loop, voice, 0, SECTION_BARS, c), d, inner(with.ending, voice, 0, SECTION_BARS, d)));
    }
    assert(in_lines_table(with.ending, 31) && in_lines_table(with.ending, 41));
    run_destroy(&with);
    run_destroy(&without);
}

/* The tritone loop with the same lines: it composes, its response reports the harmony and its plan has the rows. */
static void test_tritone(void) {
    static Note notes[MAX_NOTES];
    Run run;
    run_ok(api_request(piece_request("tritone-chromatic", LINES_HD, NULL), 1), &run);
    assert(in_lines_table(run.loop, 31) && in_lines_table(run.loop, 41));
    assert(inner(run.loop, 31, 0, 1e9, notes) > 0 && inner(run.loop, 41, 0, 1e9, notes) > 0);
    assert(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(run.document, "lines"), "harmony"), "notes")->valuedouble > 0);
    run_destroy(&run);
}

/* --- layers ----------------------------------------------------------------------------------------- */

static void test_layers(void) {
    static Note notes[MAX_NOTES];
    Run run;
    run_ok(api_request(piece_request("loop-and-ending", LINES_CL, "block"), 1), &run);
    assert(run.ending);
    assert(lines_rows(run.loop) == lines_rows(run.ending) && lines_rows(run.loop) > 2);
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(run.loop, "lines")) {
        int voice = (int)cJSON_GetObjectItemCaseSensitive(row, "voice")->valuedouble;
        int seen = 0;
        const cJSON *other = NULL;
        cJSON_ArrayForEach(other, cJSON_GetObjectItemCaseSensitive(run.loop, "lines")) {
            seen += (int)cJSON_GetObjectItemCaseSensitive(other, "voice")->valuedouble == voice ? 1 : 0;
        }
        assert(seen == 1 && in_lines_table(run.ending, voice));
    }
    size_t layered = 0;
    for (int voice = 1; voice <= 10; voice++) {
        layered += inner(run.loop, voice, 0, 1e9, notes);
    }
    assert(layered > 0);
    assert(inner(run.loop, 31, 0, 1e9, notes) > 0);

    /* Layers replace the accompaniment: a section with layers cannot be written again. */
    cJSON *request = api_request(piece_request("loop-and-ending", LINES_CL, "block"), 101);
    cJSON *from = cJSON_Parse(run.response.plan_json);
    cJSON *edit = cJSON_CreateObject();
    cJSON *lanes = cJSON_CreateArray();
    assert(from && edit && lanes && cJSON_AddItemToObject(request, "from", from));
    assert(cJSON_AddStringToObject(edit, "section", "a") && cJSON_AddItemToArray(lanes, cJSON_CreateString("all")));
    assert(cJSON_AddItemToObject(edit, "lanes", lanes) && cJSON_AddItemToObject(request, "regenerate", edit));
    Run refused;
    assert(run_request(request, &refused) == URSATZ_ERR_UNSATISFIABLE);
    assert(strcmp(refused.response.error.message, REFUSAL) == 0);
    assert(strcmp(refused.response.error.path, "/request/lines/layers") == 0);
    run_destroy(&refused);
    run_destroy(&run);
}

/* --- sized forms ------------------------------------------------------------------------------------ */

static cJSON *sized_request(const char *form, const char *meter, unsigned bars, const char *lines) {
    cJSON *request = cJSON_CreateObject();
    cJSON *parsed = cJSON_Parse(lines);
    assert(request && parsed);
    assert(cJSON_AddStringToObject(request, "schema", "ursatz-piece-request") && cJSON_AddNumberToObject(request, "schema_version", 2));
    assert(cJSON_AddStringToObject(request, "form", form) && cJSON_AddStringToObject(request, "key", "C") && cJSON_AddStringToObject(request, "mode", "major"));
    assert(cJSON_AddStringToObject(request, "meter", meter) && cJSON_AddNullToObject(request, "motive") && cJSON_AddNumberToObject(request, "bars", bars));
    assert(cJSON_AddItemToObject(request, "lines", parsed));
    return request;
}

static void test_sized(void) {
    static Note notes[MAX_NOTES];
    Run run;
    run_ok(api_request(sized_request("rounded-binary", "4/4", 16, LINES_HD), 1), &run);
    assert(in_lines_table(run.loop, 31) && in_lines_table(run.loop, 41));
    assert(inner(run.loop, 31, 0, 1e9, notes) > 0 && inner(run.loop, 41, 0, 1e9, notes) > 0);
    assert(cJSON_GetObjectItemCaseSensitive(run.document, "lines"));
    run_destroy(&run);

    run_ok(api_request(sized_request("minuet", "3/4", 24, LINES_MINUET), 1), &run);
    assert(in_lines_table(run.loop, 31) && in_lines_table(run.loop, 41) && in_lines_table(run.loop, 42));
    assert(inner(run.loop, 31, 0, 1e9, notes) > 0 && inner(run.loop, 41, 0, 1e9, notes) > 0);
    run_destroy(&run);
}

/* --- regenerate and variations ---------------------------------------------------------------------- */

static void test_regenerate(void) {
    static Note a[MAX_NOTES], b[MAX_NOTES];
    static const int DRUMS[] = {41, 42, 43, 44, 45};
    Run first, second;
    run_ok(api_request(piece_request("knight-example", LINES_HD, NULL), 1), &first);

    cJSON *request = api_request(piece_request("knight-example", LINES_HD, NULL), 101);
    cJSON *from = cJSON_Parse(first.response.plan_json);
    cJSON *edit = cJSON_CreateObject();
    cJSON *lanes = cJSON_CreateArray();
    assert(from && edit && lanes && cJSON_AddItemToObject(request, "from", from));
    assert(cJSON_AddStringToObject(edit, "section", "c") && cJSON_AddItemToArray(lanes, cJSON_CreateString("all")));
    assert(cJSON_AddItemToObject(edit, "lanes", lanes) && cJSON_AddItemToObject(request, "regenerate", edit));
    run_ok(request, &second);

    /* The other sections' lines are as they were; `c` (bars 20 to 28) has harmony and drums in every bar. */
    for (int voice = 31; voice <= 45; voice++) {
        if (voice > 31 && voice < 41) {
            continue;
        }
        assert(same_notes(a, inner(first.loop, voice, 0, 20.0, a), b, inner(second.loop, voice, 0, 20.0, b)));
        assert(same_notes(a, inner(first.loop, voice, 28.0, 1e9, a), b, inner(second.loop, voice, 28.0, 1e9, b)));
    }
    assert(inner(second.loop, 31, 20.0, 28.0, a) > 0);
    for (double bar = 20.0; bar < 28.0; bar += 1.0) {
        assert(starts_in(second.loop, DRUMS, 5, bar, bar + 1.0));
    }
    assert(!starts_in(second.loop, DRUMS, 5, SECTION_BARS, SECTION_BARS + 1.0));
    assert(same_notes(a, melody(first.loop, 0, 20.0, a), b, melody(second.loop, 0, 20.0, b)));
    run_destroy(&second);

    /* The variations of a section are written without lines. */
    request = api_request(piece_request("knight-example", LINES_HD, NULL), 1);
    from = cJSON_Parse(first.response.plan_json);
    cJSON *variations = cJSON_CreateObject();
    lanes = cJSON_CreateArray();
    assert(from && variations && lanes && cJSON_AddItemToObject(request, "from", from));
    assert(cJSON_AddItemToArray(lanes, cJSON_CreateString("harmony")) && cJSON_AddItemToObject(variations, "lanes", lanes));
    assert(cJSON_AddStringToObject(variations, "section", "a") && cJSON_AddNumberToObject(variations, "count", 2));
    assert(cJSON_AddItemToObject(request, "variations", variations));
    char *printed = print(request);
    ComposerResponse response;
    assert(composer_api_piece_variations(test_context(), printed, NULL, &response) == URSATZ_ERR_UNSATISFIABLE);
    assert(strcmp(response.error.path, "/request/lines") == 0);
    composer_response_destroy(&response);
    free(printed);
    run_destroy(&first);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    test_knight();
    test_tritone();
    test_layers();
    test_sized();
    test_regenerate();
    printf("ok\n");
    return 0;
}
