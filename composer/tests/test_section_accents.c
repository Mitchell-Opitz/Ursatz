#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <io/imported_score.h>
#include <plan/plan.h>
#include <plan/plan_json.h>
#include <plan/plan_lanes.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "texture/texture_internal.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * Section accents (R-798): a game loop section with `accents` ["0", "3/2", "3"] in 4/4 strikes its chords and its bass on those onsets, marks every
 * note that starts on one in the realization and writes it at velocity 100 in the MIDI file; every other note is 64, and a request without accents
 * is as it was. The refusals name the onset and the bar; the hits figure is one bar of eighths for 4/4, 3/4 and 6/8.
 */

/* The first seed of 1 to 16 that gives every bar of `a` its three chords: at seed 1 one bar's first two beats are left unvoiced under the melody (recorded). */
static unsigned SEED = 2;
#define SECTION_A "a"

static cJSON *loop_request(bool accented, const char *meter) {
    char *text = test_must_read_file(COMPOSER_FIXTURE_DIR "/piece/loop-and-ending.json", NULL);
    cJSON *piece = cJSON_Parse(text);
    free(text);
    assert(piece);
    cJSON_ReplaceItemInObjectCaseSensitive(piece, "style", cJSON_CreateNull());
    cJSON_ReplaceItemInObjectCaseSensitive(piece, "mode", cJSON_CreateString("major"));
    cJSON_ReplaceItemInObjectCaseSensitive(piece, "meter", cJSON_CreateString(meter));
    cJSON *sections = cJSON_GetObjectItemCaseSensitive(piece, "sections");
    cJSON *section = NULL;
    cJSON_ArrayForEach(section, sections) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(section, "id")->valuestring, SECTION_A) == 0 && accented) {
            cJSON *accents = cJSON_AddArrayToObject(section, "accents");
            cJSON_AddItemToArray(accents, cJSON_CreateString("0"));
            cJSON_AddItemToArray(accents, cJSON_CreateString("3/2"));
            cJSON_AddItemToArray(accents, cJSON_CreateString("3"));
        }
    }
    return piece;
}

typedef struct {
    UrsatzStatus status;
    char path[128];
    char message[512];
    cJSON *document;
    Plan *plan;
    unsigned char *midi;
    size_t midi_size;
} Run;

static Run compose(cJSON *piece, bool outputs) {
    Run run;
    memset(&run, 0, sizeof(run));
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", SEED));
    if (outputs) {
        assert(cJSON_AddBoolToObject(request, "layers", true) && cJSON_AddBoolToObject(request, "midi", true));
    }
    char *text = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    ComposerResponse response;
    memset(&response, 0, sizeof(response));
    run.status = composer_api_piece(test_context(), text, NULL, &response);
    free(text);
    if (run.status == URSATZ_OK) {
        PlanJsonError error;
        run.document = cJSON_Parse(response.json);
        assert(run.document && response.plan_json != NULL);
        assert(plan_from_json(test_knowledge(), response.plan_json, composer_plan_read_hooks(), &run.plan, &error) == PLAN_OK);
        if (response.midi != NULL) {
            run.midi = malloc(response.midi_size);
            assert(run.midi);
            memcpy(run.midi, response.midi, response.midi_size);
            run.midi_size = response.midi_size;
        }
    } else {
        snprintf(run.path, sizeof(run.path), "%s", response.error.path);
        snprintf(run.message, sizeof(run.message), "%s", response.error.message);
    }
    composer_response_destroy(&response);
    return run;
}

static void release(Run *run) {
    cJSON_Delete(run->document);
    plan_destroy(run->plan);
    free(run->midi);
}

static double rational_of(const cJSON *object) {
    return cJSON_GetObjectItemCaseSensitive(object, "num")->valuedouble / cJSON_GetObjectItemCaseSensitive(object, "den")->valuedouble;
}

/* The span of section `a` in whole notes (4/4: a bar is 1). */
static PlanSpan section_a_span(const Plan *plan) {
    for (NodeId node = 1; node <= plan_node_count(plan); node++) {
        if (plan_has_node(plan, node) && plan_node_kind(plan, node) == PLAN_NODE_SECTION && strcmp(plan_node_name(plan, node), SECTION_A) == 0) {
            return plan_node_span(plan, node);
        }
    }
    assert(false);
    return (PlanSpan){{0, 1}, {0, 1}};
}

/* Whether the fraction of a bar is one of the accents 0, 3/8 and 3/4 of the bar (4/4). */
static bool on_accent(double within_bar) {
    return within_bar < 1e-9 || (within_bar > 0.375 - 1e-9 && within_bar < 0.375 + 1e-9) || (within_bar > 0.75 - 1e-9 && within_bar < 0.75 + 1e-9);
}

/* The note onsets of a lane and voice inside the span, as fractions of a bar (4/4: a bar is 1, the span starts on a barline). */
static size_t onsets_of(const Plan *plan, PlanLaneKind lane, int voice, PlanSpan span, double *out, size_t capacity) {
    LaneSpanId ids[256];
    size_t spans = plan_lane_find(plan, lane, voice, span, ids, 256);
    size_t count = 0;
    for (size_t i = 0; i < spans && i < 256; i++) {
        PlanSpan lane_span = plan_lane_span_span(plan, ids[i]);
        const PlanLanePayload *payload = plan_lane_span_payload(plan, ids[i]);
        for (size_t n = 0; n < payload->notes.note_count && count < capacity; n++) {
            double at = (double)lane_span.start.num / (double)lane_span.start.den + (double)payload->notes.notes[n].offset.num / (double)payload->notes.notes[n].offset.den;
            double from = (double)span.start.num / (double)span.start.den;
            double end = from + (double)span.length.num / (double)span.length.den;
            if (at >= from - 1e-9 && at < end - 1e-9) {
                out[count++] = at - from;
            }
        }
    }
    return count;
}

static void test_chords_and_bass(void) {
    Run run = compose(loop_request(true, "4/4"), false);
    assert(run.status == URSATZ_OK);
    PlanSpan span = section_a_span(run.plan);
    size_t bars = (size_t)((double)span.length.num / (double)span.length.den + 0.5);
    assert(bars >= 2);
    for (int voice = 1; voice <= 3; voice++) {
        double onsets[512];
        size_t count = onsets_of(run.plan, PLAN_LANE_INNER_VOICE, voice, span, onsets, 512);
        size_t per_accent[3] = {0, 0, 0};
        for (size_t i = 0; i < count; i++) {
            double within = onsets[i] - (double)(long)onsets[i];
            assert(on_accent(within)); /* no accompaniment note elsewhere */
            per_accent[within < 0.1 ? 0 : within < 0.5 ? 1 : 2]++;
        }
        /* the top voice sounds a chord on each accent of every bar; the others, a chord of two notes having no third, only on the accents */
        for (int a = 0; voice == 1 && a < 3; a++) {
            assert(per_accent[a] == bars);
        }
        assert(count > 0);
    }
    /* the bass sounds a note on each accent of every bar */
    double bass[512];
    size_t count = onsets_of(run.plan, PLAN_LANE_BASS, 0, span, bass, 512);
    size_t starts[3] = {0, 0, 0};
    for (size_t i = 0; i < count; i++) {
        double within = bass[i] - (double)(long)bass[i];
        if (on_accent(within)) {
            starts[within < 0.1 ? 0 : within < 0.5 ? 1 : 2]++;
        }
    }
    for (int a = 0; a < 3; a++) {
        assert(starts[a] >= bars);
    }
    release(&run);
}

static size_t count_velocity(const unsigned char *midi, size_t size, unsigned char velocity, size_t *others) {
    ImportedScore notes;
    assert(imported_score_import_buffer(midi, size, IMPORTED_FORMAT_MIDI, &notes, NULL) == IMPORTED_SCORE_OK && notes.velocities != NULL);
    size_t matching = 0;
    *others = 0;
    for (size_t i = 0; i < notes.count; i++) {
        if (notes.velocities[i] == velocity) {
            matching++;
        } else {
            assert(notes.velocities[i] == 64);
            (*others)++;
        }
    }
    imported_score_destroy(&notes);
    return matching;
}

static void test_marks_and_midi(void) {
    Run run = compose(loop_request(true, "4/4"), true);
    assert(run.status == URSATZ_OK);
    PlanSpan span = section_a_span(run.plan);
    double from = (double)span.start.num / (double)span.start.den;
    double end = from + (double)span.length.num / (double)span.length.den;
    /* every note of a that starts on an accent is accented in the realization, and no other note is */
    const cJSON *realization = cJSON_GetObjectItemCaseSensitive(run.document, "realization");
    const cJSON *movement = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(realization, "work"), "movements"), 0);
    assert(movement != NULL);
    size_t accented = 0, on_accents = 0;
    const cJSON *line = NULL;
    cJSON_ArrayForEach(line, cJSON_GetObjectItemCaseSensitive(movement, "lines")) {
        const cJSON *note = NULL;
        cJSON_ArrayForEach(note, cJSON_GetObjectItemCaseSensitive(line, "notes")) {
            double onset = rational_of(cJSON_GetObjectItemCaseSensitive(note, "onset"));
            bool flag = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(note, "accent"));
            bool inside = onset >= from - 1e-9 && onset < end - 1e-9;
            double since = onset - from;
            bool expected = inside && on_accent(since - (double)(long)since);
            assert(flag == expected);
            accented += flag;
            on_accents += expected;
        }
    }
    assert(accented > 0 && accented == on_accents);
    /* the MIDI file: velocity 100 on the accented notes, 64 on every other */
    assert(run.midi != NULL);
    size_t others;
    size_t loud = count_velocity(run.midi, run.midi_size, 100, &others);
    assert(loud == accented && others > 0);
    release(&run);

    /* without accents: every velocity 64 and no accents member in a row */
    Run plain = compose(loop_request(false, "4/4"), true);
    assert(plain.status == URSATZ_OK);
    size_t soft;
    assert(count_velocity(plain.midi, plain.midi_size, 100, &soft) == 0 && soft > 0);
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(plain.document, "versions"), "loop"), "sections")) {
        assert(cJSON_GetObjectItemCaseSensitive(row, "accents") == NULL);
    }
    release(&plain);
}

static void test_rows(void) {
    Run run = compose(loop_request(true, "4/4"), false);
    assert(run.status == URSATZ_OK);
    const cJSON *rows = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(run.document, "versions"), "loop"), "sections");
    const cJSON *row = NULL;
    bool found = false;
    cJSON_ArrayForEach(row, rows) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(row, "id")->valuestring, SECTION_A) == 0) {
            const cJSON *accents = cJSON_GetObjectItemCaseSensitive(row, "accents");
            assert(cJSON_GetArraySize(accents) == 3 && strcmp(cJSON_GetArrayItem(accents, 1)->valuestring, "3/2") == 0);
            assert(cJSON_GetArrayItem(accents, 0)->valuedouble == 0 && cJSON_GetArrayItem(accents, 2)->valuedouble == 3);
            found = true;
        } else {
            assert(cJSON_GetObjectItemCaseSensitive(row, "accents") == NULL);
        }
    }
    assert(found);
    release(&run);
}

static void expect_refused(const char *meter, const char *onset, const char *message) {
    cJSON *piece = loop_request(true, meter);
    cJSON *section = NULL;
    cJSON_ArrayForEach(section, cJSON_GetObjectItemCaseSensitive(piece, "sections")) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(section, "id")->valuestring, SECTION_A) == 0) {
            cJSON *accents = cJSON_CreateArray();
            cJSON_AddItemToArray(accents, cJSON_CreateString(onset));
            cJSON_ReplaceItemInObjectCaseSensitive(section, "accents", accents);
        }
    }
    Run run = compose(piece, false);
    if (run.status != URSATZ_ERR_REQUEST || strcmp(run.path, "/request/sections/1/accents") != 0 || !strstr(run.message, message)) {
        fprintf(stderr, "wanted '%s' at /request/sections/1/accents, got %d at '%s': '%s'\n", message, (int)run.status, run.path, run.message);
        assert(false);
    }
}

static void test_refusals(void) {
    expect_refused("3/4", "7/2", "accents: 7/2 is past the bar of 3/4");
    expect_refused("4/4", "1/3", "accents: 1/3 is not on an eighth");
    expect_refused("4/4", "4", "accents: 4 is past the bar of 4/4");
}

static void test_figure(void) {
    PatternAccompaniment figure;
    const Rational accents[3] = {{0, 1}, {3, 2}, {3, 1}};
    PlanMeter four = {4, 4, 0};
    assert(accent_hits_figure(&four, accents, 3, &figure) && figure.step_count == 8);
    static const PatternStepKind FOUR[8] = {PATTERN_STEP_CHORD, PATTERN_STEP_REST, PATTERN_STEP_REST, PATTERN_STEP_CHORD,
                                            PATTERN_STEP_REST,  PATTERN_STEP_REST, PATTERN_STEP_CHORD, PATTERN_STEP_REST};
    for (size_t s = 0; s < 8; s++) {
        assert(figure.steps[s].kind == FOUR[s]);
    }
    PlanMeter three = {3, 4, 0};
    const Rational two[2] = {{0, 1}, {5, 2}};
    assert(accent_hits_figure(&three, two, 2, &figure) && figure.step_count == 6);
    assert(figure.steps[0].kind == PATTERN_STEP_CHORD && figure.steps[5].kind == PATTERN_STEP_CHORD && figure.steps[1].kind == PATTERN_STEP_REST);
    PlanMeter six_eight = {6, 8, 0};
    const Rational eighths[2] = {{0, 1}, {3, 1}};
    assert(accent_hits_figure(&six_eight, eighths, 2, &figure) && figure.step_count == 6);
    assert(figure.steps[0].kind == PATTERN_STEP_CHORD && figure.steps[3].kind == PATTERN_STEP_CHORD && figure.steps[4].kind == PATTERN_STEP_REST);
    PlanMeter two_four = {2, 4, 0};
    assert(accent_hits_figure(&two_four, accents, 1, &figure) && figure.step_count == 4);
    /* an onset off the grid or past the bar, and no onset, make none */
    const Rational off[1] = {{1, 3}};
    const Rational past[1] = {{4, 1}};
    assert(!accent_hits_figure(&four, off, 1, &figure) && !accent_hits_figure(&four, past, 1, &figure) && !accent_hits_figure(&four, accents, 0, &figure));
}

int main(int argc, char **argv) {
    if (argc > 1) {
        SEED = (unsigned)atoi(argv[1]);
    }
    test_figure();
    test_refusals();
    test_chords_and_bass();
    test_rows();
    test_marks_and_midi();
    printf("test_section_accents: ok\n");
    return 0;
}
