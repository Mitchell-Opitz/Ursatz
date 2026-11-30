#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <cJSON.h>
#include <io/imported_score.h>
#include <plan/plan.h>
#include <plan/plan_json.h>
#include <plan/plan_lanes.h>
#include <ursatz_composer/composer_api.h>

#include "harmony/connect_move.h"
#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * Gate 2 of P71 (R-807): the connecting phrase cases (`make_cases.py --connect` of phases/P71-measure, copied under fixtures/piece/connect) and Michelle's tritone
 * transition (fixtures/piece/knight-transition.json) on seeds 1 to 10 each. A seed counts when the piece composes at it. In every piece composed at its own
 * seed each connecting phrase is checked: its key spans split at its half, its chords are the planner's (connect_move_plan) from the key before it to its own,
 * its last chord is V7 of the key it reaches, and the next section's first chord is I there. In the knight transition T's lines strike the accents 0, 3/2 and 3 of every
 * bar (the melody, the bass and the top accompaniment voice every one), every note that starts on an accent is accented in
 * the layers and velocity 100 in the MIDI file, and no other note is. Each of the eight cases is pinned at least 9 of 10, the knight transition at its measured count, 10.
 * Run with `fast` for seed 1 of the knight transition and tritone-chromatic (the smoke test), with `measure` to print the counts.
 */

typedef struct {
    const char *name;
    const char *file;
    int pinned; /* the least number of seeds 1 to 10 that must compose at their own seed */
} Case;

static const Case CASES[] = {
    {"tritone-chromatic", "piece/connect/tritone-chromatic.json", 9},
    {"tritone-chromatic-abrupt", "piece/connect/tritone-chromatic-abrupt.json", 9},
    {"tritone-common-tone", "piece/connect/tritone-common-tone.json", 9},
    {"tritone-direct-abrupt", "piece/connect/tritone-direct-abrupt.json", 9},
    {"tritone-chromatic-8", "piece/connect/tritone-chromatic-8.json", 9},
    {"dominant-pivot", "piece/connect/dominant-pivot.json", 9},
    {"mediant-common-tone", "piece/connect/mediant-common-tone.json", 9},
    {"minor-tritone-chromatic-3-4", "piece/connect/minor-tritone-chromatic-3-4.json", 9},
    {"knight-transition", "piece/knight-transition.json", 10}, /* measured: 10 of 10 (at least 7 was the plan's floor) */
};
#define CASE_COUNT (sizeof(CASES) / sizeof(CASES[0]))
#define KNIGHT_INDEX (CASE_COUNT - 1)

typedef struct {
    UrsatzStatus status;
    unsigned long seed; /* the seed the piece composed at */
    cJSON *document;
    Plan *plan;
    unsigned char *midi;
    size_t midi_size;
} Run;

static bool MEASURE = false;

static Run compose(const char *file, unsigned long seed, bool outputs) {
    Run run;
    memset(&run, 0, sizeof(run));
    char path[512];
    snprintf(path, sizeof path, "%s/%s", COMPOSER_FIXTURE_DIR, file);
    char *text = test_must_read_file(path, NULL);
    cJSON *piece = cJSON_Parse(text);
    free(text);
    assert(piece);
    cJSON *request = cJSON_CreateObject();
    assert(request && cJSON_AddItemToObject(request, "request", piece) && cJSON_AddNumberToObject(request, "seed", (double)seed));
    if (outputs) {
        assert(cJSON_AddBoolToObject(request, "layers", true) && cJSON_AddBoolToObject(request, "midi", true));
    }
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    ComposerResponse response;
    memset(&response, 0, sizeof(response));
    run.status = composer_api_piece(test_context(), printed, NULL, &response);
    free(printed);
    if (run.status == URSATZ_OK) {
        PlanJsonError error;
        run.document = cJSON_Parse(response.json);
        assert(run.document && response.plan_json != NULL);
        assert(plan_from_json(test_knowledge(), response.plan_json, composer_plan_read_hooks(), &run.plan, &error) == PLAN_OK);
        run.seed = (unsigned long)cJSON_GetObjectItemCaseSensitive(run.document, "seed")->valuedouble;
        if (response.midi != NULL) {
            run.midi = malloc(response.midi_size);
            assert(run.midi);
            memcpy(run.midi, response.midi, response.midi_size);
            run.midi_size = response.midi_size;
        }
    }
    composer_response_destroy(&response);
    return run;
}

static void release(Run *run) {
    cJSON_Delete(run->document);
    plan_destroy(run->plan);
    free(run->midi);
}

static const cJSON *request_of(const char *file, cJSON **owned) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s", COMPOSER_FIXTURE_DIR, file);
    char *text = test_must_read_file(path, NULL);
    *owned = cJSON_Parse(text);
    free(text);
    assert(*owned);
    return *owned;
}

static const cJSON *row_of(const Run *run, const char *id) {
    const cJSON *loop = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(run->document, "versions"), "loop");
    const cJSON *row = NULL;
    cJSON_ArrayForEach(row, cJSON_GetObjectItemCaseSensitive(loop, "sections")) {
        if (strcmp(cJSON_GetObjectItemCaseSensitive(row, "id")->valuestring, id) == 0) {
            return row;
        }
    }
    assert(false);
    return NULL;
}

static const char *text_of(const cJSON *object, const char *name) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    assert(cJSON_IsString(item));
    return item->valuestring;
}

/* The pitch class of the tonic of "C major", "F# major", "Eb minor"; the material word is the rest. */
static SpelledKey key_of_text(const char *text) {
    static const int LETTER[7] = {9, 11, 0, 2, 4, 5, 7};
    assert(text[0] >= 'A' && text[0] <= 'G');
    int pitch_class = LETTER[text[0] - 'A'];
    const char *at = text + 1;
    for (; *at == '#' || *at == 'b'; at++) {
        pitch_class += *at == '#' ? 1 : -1;
    }
    assert(*at == ' ');
    return test_key(((pitch_class % 12) + 12) % 12, at + 1);
}

typedef struct {
    int beats;
    int unit;
} Meter;

static bool starts_at(const PlanSpan *span, long bar, Meter meter) {
    return span->start.num * meter.unit == bar * meter.beats * span->start.den;
}

/* The numeral of the harmony span that starts at the beginning of the bar; NULL when none does. */
static const char *numeral_at(const Plan *plan, long bar, Meter meter) {
    LaneSpanId ids[512];
    size_t count = plan_lane_find(plan, PLAN_LANE_HARMONY, 0, plan_node_span(plan, plan_root(plan)), ids, 512);
    for (size_t i = 0; i < count; i++) {
        PlanSpan span = plan_lane_span_span(plan, ids[i]);
        if (starts_at(&span, bar, meter)) {
            return plan_lane_span_payload(plan, ids[i])->harmony.roman_numeral;
        }
    }
    return NULL;
}

static bool key_span_at(const Plan *plan, long bar, Meter meter) {
    LaneSpanId ids[32];
    size_t count = plan_lane_find(plan, PLAN_LANE_REGION, 0, plan_node_span(plan, plan_root(plan)), ids, 32);
    for (size_t i = 0; i < count && i < 32; i++) {
        PlanSpan span = plan_lane_span_span(plan, ids[i]);
        if (starts_at(&span, bar, meter)) {
            return true;
        }
    }
    return false;
}

/* The checks of every connecting phrase of a composed piece; the start bar of the phrase `id` is returned for the one with it (-1 when none). */
static long check_phrases(const Case *item, const Run *run, const cJSON *request, const char *id) {
    const cJSON *meter_text = cJSON_GetObjectItemCaseSensitive(request, "meter");
    Meter meter;
    assert(sscanf(meter_text->valuestring, "%d/%d", &meter.beats, &meter.unit) == 2);
    long bar = 0;
    long found = -1;
    const cJSON *sections = cJSON_GetObjectItemCaseSensitive(request, "sections");
    const cJSON *section = NULL;
    cJSON_ArrayForEach(section, sections) {
        long bars = (long)cJSON_GetObjectItemCaseSensitive(section, "bars")->valuedouble;
        const char *section_id = text_of(section, "id");
        if (id && strcmp(section_id, id) == 0) {
            found = bar;
        }
        if (cJSON_GetObjectItemCaseSensitive(section, "connect")) {
            const cJSON *connect = cJSON_GetObjectItemCaseSensitive(row_of(run, section_id), "connect");
            if (!connect) {
                fprintf(stderr, "%s seed %lu: row %s has no connect\n", item->name, run->seed, section_id);
                assert(false);
            }
            /* the key lane splits at the half of the phrase */
            assert(key_span_at(run->plan, bar + bars / 2, meter));
            /* the chords are the planner's, from the key before it to its own */
            SpelledKey from = key_of_text(text_of(connect, "from"));
            SpelledKey to = key_of_text(text_of(connect, "to"));
            ConnectMove move;
            ConnectSmoothness smoothness;
            assert(connect_move_from_name(text_of(connect, "move"), &move) && connect_smoothness_from_name(text_of(connect, "smoothness"), &smoothness));
            ConnectPlan planned;
            char message[256];
            assert(connect_move_plan(test_composer_chords(), &from, &to, move, smoothness, (size_t)bars, &planned, message, sizeof message) == URSATZ_OK);
            for (long b = 0; b < bars; b++) {
                const char *numeral = numeral_at(run->plan, bar + b, meter);
                /* the plan writes a numeral by its chord's quality (iii for the planner's III): the same chord */
                if (!numeral || strcasecmp(numeral, planned.chords[b]) != 0) {
                    fprintf(stderr, "%s seed %lu: %s bar %ld is %s, the planner's is %s\n", item->name, run->seed, section_id, b + 1, numeral ? numeral : "(none)", planned.chords[b]);
                    assert(false);
                }
            }
            /* the last chord is V7 of the key it reaches, and the next section opens on I there */
            assert(strcmp(planned.chords[bars - 1], "V7") == 0 && strcmp(numeral_at(run->plan, bar + bars - 1, meter), "V7") == 0);
            if (section->next) {
                const char *first = numeral_at(run->plan, bar + bars, meter);
                if (!first || strcasecmp(first, "I") != 0) {
                    fprintf(stderr, "%s seed %lu: the section after %s opens on %s, not I\n", item->name, run->seed, section_id, first ? first : "(none)");
                    assert(false);
                }
            }
        }
        bar += bars;
    }
    return found;
}

static bool near_accent(double within_bar) {
    return within_bar < 0.01 || (within_bar > 0.37 && within_bar < 0.38) || (within_bar > 0.74 && within_bar < 0.76);
}

static double rational_of(const cJSON *object) {
    return cJSON_GetObjectItemCaseSensitive(object, "num")->valuedouble / cJSON_GetObjectItemCaseSensitive(object, "den")->valuedouble;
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

/* T of the knight transition: bars 17 to 20 of 4/4. Its lines strike the accents; accents are marked in the layers and loud in the MIDI file. */
static void check_knight_accents(const Run *run, unsigned long seed) {
    const double from = 16.0;
    const double to = 20.0;
    const cJSON *realization = cJSON_GetObjectItemCaseSensitive(run->document, "realization");
    const cJSON *movement = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(realization, "work"), "movements"), 0);
    assert(movement != NULL);
    size_t accented = 0;
    static const char *const LINES[3] = {"melody", "bass", "inner-1"};
    size_t struck[3][4] = {{0}};
    const cJSON *line = NULL;
    cJSON_ArrayForEach(line, cJSON_GetObjectItemCaseSensitive(movement, "lines")) {
        const char *line_id = text_of(line, "id");
        const cJSON *note = NULL;
        cJSON_ArrayForEach(note, cJSON_GetObjectItemCaseSensitive(line, "notes")) {
            double onset = rational_of(cJSON_GetObjectItemCaseSensitive(note, "onset"));
            bool flag = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(note, "accent"));
            bool inside = onset >= from - 1e-9 && onset < to - 1e-9;
            bool expected = inside && near_accent(onset - (double)(long)onset);
            if (flag != expected) {
                fprintf(stderr, "seed %lu: %s note at %.3f accent %d, wanted %d\n", seed, line_id, onset, flag, expected);
                assert(false);
            }
            accented += flag;
            for (int l = 0; l < 3 && expected; l++) {
                if (strcmp(line_id, LINES[l]) == 0) {
                    struck[l][(size_t)(onset - from)]++;
                }
            }
        }
    }
    for (int l = 0; l < 3; l++) {
        for (int bar = 0; bar < 4; bar++) {
            if (MEASURE) {
                printf("seed %lu %s bar %d accents struck %zu\n", seed, LINES[l], bar + 1, struck[l][bar]);
            }
            assert(struck[l][bar] >= 3); /* the melody, the bass and the top accompaniment voice strike every accent of every bar */
        }
    }
    assert(accented > 0);
    assert(run->midi != NULL);
    size_t others;
    assert(count_velocity(run->midi, run->midi_size, 100, &others) == accented && others > 0);
}

/* One case on seeds first to last: the count that composed at their own seed. */
static int sweep(const Case *item, unsigned long first, unsigned long last, bool knight) {
    int composed = 0;
    for (unsigned long seed = first; seed <= last; seed++) {
        Run run = compose(item->file, seed, knight);
        if (run.status == URSATZ_OK && run.seed == seed) {
            composed++;
            cJSON *owned = NULL;
            const cJSON *request = request_of(item->file, &owned);
            check_phrases(item, &run, request, NULL);
            if (knight) {
                check_knight_accents(&run, seed);
            }
            cJSON_Delete(owned);
        }
        release(&run);
    }
    printf("%s: %d of %lu composed at their own seed\n", item->name, composed, last - first + 1);
    return composed;
}

int main(int argc, char **argv) {
    bool fast = argc > 1 && strcmp(argv[1], "fast") == 0;
    MEASURE = argc > 1 && strcmp(argv[1], "measure") == 0;
    for (size_t i = 0; i < CASE_COUNT; i++) {
        bool smoke_case = i == KNIGHT_INDEX || strcmp(CASES[i].name, "tritone-chromatic") == 0;
        if (fast && !smoke_case) {
            continue;
        }
        int composed = sweep(&CASES[i], 1, fast ? 1 : 10, i == KNIGHT_INDEX);
        if (fast) {
            assert(composed == 1);
        } else if (!MEASURE && composed < CASES[i].pinned) {
            fprintf(stderr, "%s: %d composed, at least %d are pinned\n", CASES[i].name, composed, CASES[i].pinned);
            return 1;
        }
    }
    printf("test_connecting_phrase_sweep: ok\n");
    return 0;
}
