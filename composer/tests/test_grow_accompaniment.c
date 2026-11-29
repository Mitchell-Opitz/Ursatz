#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <theory/vocabulary/texture_rules.h>

#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/grow.h>
#include <plan/plan_json.h>
#include <plan/plan_state.h>

#include "accompaniment_check.h"
#include "texture_heard.h"
#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"

/*
 * Themes grown with an accompaniment, seeds 1 to 10, in C major 4/4 and D minor 3/4, for each pattern. Run with no
 * argument, each must complete and every hard rule must hold in the plan it leaves (accompaniment_check.h, worked out
 * from the lanes and not from the operator), and the same seed must give the same plan. Run with "heard", themes are
 * grown to be heard as melody and accompaniment and the share that standard-texture hears so in every measure is
 * printed; below 100% the run fails, and that failure is expected (docs/accompaniment.md). Run with "smoke", seed 1 alone
 * is grown in every scenario and pattern and every check that holds for one theme runs on it, without the share of
 * measures heard as homophony over the themes (B11 of P56 registers it as test_grow_accompaniment_smoke). Both also compose the octave pulse as the
 * accompaniment of a u51 theme request (P73 B5, R-792): seed 1 alone with "smoke", seeds 1 to 8 (at least 7 compose) otherwise.
 */

#define SEEDS 10

typedef struct {
    const char *name;
    int tonic;
    HarmonyMode mode;
    int beats;
    int unit;
    const char *motive;
} Scenario;

static const Scenario SCENARIOS[] = {
    {"C major 4/4", 0, HARMONY_MODE_MAJOR, 4, 4, "E4:q G4:e F4:e D4:q C4:q"},
    {"D minor 3/4", 2, HARMONY_MODE_MINOR, 3, 4, "F4:q A4:e G4:e E4:q"},
};
#define SCENARIO_COUNT (sizeof(SCENARIOS) / sizeof(SCENARIOS[0]))

static const PlanAccompanimentPattern PATTERNS[] = {PLAN_ACCOMPANIMENT_BLOCK, PLAN_ACCOMPANIMENT_ARPEGGIATED,
                                                    PLAN_ACCOMPANIMENT_ALBERTI, PLAN_ACCOMPANIMENT_OOM_PAH,
                                                    PLAN_ACCOMPANIMENT_ANY};
static const char *const PATTERN_NAMES[] = {"block", "arpeggiated", "alberti", "oom-pah", "any"};
#define PATTERN_COUNT (sizeof(PATTERNS) / sizeof(PATTERNS[0]))

static Motive make_motive(const Scenario *scenario) {
    Motive motive;
    MotiveOptions options;
    memset(&options, 0, sizeof(options));
    options.knowledge = test_knowledge();
    options.has_meter = true;
    options.meter.beats_per_bar = scenario->beats;
    options.meter.beat_unit = scenario->unit;
    assert(motive_from_notes_text(scenario->motive, &options, &motive, NULL) == MOTIVE_OK);
    return motive;
}

static GrowRequest make_request(const Scenario *scenario, const Motive *motive, PlanAccompaniment accompaniment) {
    GrowRequest request;
    memset(&request, 0, sizeof(request));
    request.motive = motive;
    request.key = test_key_mode(scenario->tonic, scenario->mode);
    request.meter.beats_per_bar = scenario->beats;
    request.meter.beat_unit = scenario->unit;
    request.bars = 8;
    request.pairing.beginning = SECTION_BEGINNING_PRESENTATION;
    request.pairing.ending = SECTION_ENDING_CONTINUATION;
    request.cadence = CADENCE_TYPE_PERFECT_AUTHENTIC;
    request.has_accompaniment = true;
    request.accompaniment = accompaniment;
    return request;
}

static GrowResult grow(const GrowRequest *request, unsigned long seed, Plan **plan, GrowOutcome *outcome) {
    GrowConfig config;
    memset(&config, 0, sizeof(config));
    config.knowledge = test_knowledge();
    memset(outcome, 0, sizeof(*outcome));
    config.seed = seed;
    assert(grow_build_plan_checked(request, plan, NULL) == GROW_OK);
    return grow_run(*plan, &config, outcome);
}

/* The voices a written theme has: 1 to 3, the notes in each, and whether any span is still open. */
static void voice_notes(const Plan *plan, PlanSpan span, size_t notes[3], size_t spans[3]) {
    for (int voice = 1; voice <= 3; voice++) {
        LaneSpanId ids[64];
        size_t found = plan_lane_find(plan, PLAN_LANE_INNER_VOICE, voice, span, ids, 64);
        assert(found <= 64);
        notes[voice - 1] = 0;
        spans[voice - 1] = found;
        for (size_t i = 0; i < found; i++) {
            assert(plan_lane_span_state(plan, ids[i]) == PLAN_STATE_REALIZED);
            notes[voice - 1] += plan_lane_span_payload(plan, ids[i])->notes.note_count;
        }
    }
}

static void test_hard_rules(unsigned long last_seed) {
    size_t themes = 0;
    size_t checked = 0;
    for (size_t s = 0; s < SCENARIO_COUNT; s++) {
        Motive motive = make_motive(&SCENARIOS[s]);
        for (size_t p = 0; p < PATTERN_COUNT; p++) {
            PlanAccompaniment accompaniment;
            memset(&accompaniment, 0, sizeof(accompaniment));
            accompaniment.pattern = PATTERNS[p];
            accompaniment.texture = -1;
            GrowRequest request = make_request(&SCENARIOS[s], &motive, accompaniment);
            for (unsigned long seed = 1; seed <= last_seed; seed++) {
                Plan *plan = NULL;
                GrowOutcome outcome;
                GrowResult result = grow(&request, seed, &plan, &outcome);
                if (result != GROW_OK) {
                    fprintf(stderr, "%s, %s, seed %lu: %s (stage %s)\n", SCENARIOS[s].name, PATTERN_NAMES[p], seed,
                            grow_result_name(result), grow_stage_name(outcome.stuck_stage));
                }
                assert(result == GROW_OK && !outcome.stuck);
                assert(outcome.records[GROW_STAGE_TEXTURE] != NULL);

                NodeId theme = test_find_node(plan, "theme");
                PlanSpan span = plan_node_span(plan, theme);
                SpelledKey key = test_key_mode(SCENARIOS[s].tonic, SCENARIOS[s].mode);
                checked += check_accompaniment(plan, span, key, PLAN_ACCOMPANIMENT_DEFAULT_LOW,
                                               PLAN_ACCOMPANIMENT_DEFAULT_HIGH);
                size_t notes[3];
                size_t spans[3];
                voice_notes(plan, span, notes, spans);
                assert(notes[0] > 0);
                if (PATTERNS[p] == PLAN_ACCOMPANIMENT_ARPEGGIATED || PATTERNS[p] == PLAN_ACCOMPANIMENT_ALBERTI) {
                    /* One line: no other voice has a span. */
                    assert(spans[1] == 0 && spans[2] == 0);
                } else {
                    assert(spans[1] > 0 && spans[2] > 0);
                    if (PATTERNS[p] != PLAN_ACCOMPANIMENT_ANY) {
                        assert(notes[1] > 0 && notes[2] > 0);
                    }
                }

                /* The same seed gives the same plan, accompaniment and all. */
                if (seed <= 3) {
                    Plan *again = NULL;
                    GrowOutcome second;
                    assert(grow(&request, seed, &again, &second) == GROW_OK);
                    char *a = plan_to_json(plan, test_plan_producer(), NULL);
                    char *b = plan_to_json(again, test_plan_producer(), NULL);
                    assert(a && b && strcmp(a, b) == 0);
                    free(a);
                    free(b);
                    grow_outcome_destroy(&second);
                    plan_destroy(again);
                }
                grow_outcome_destroy(&outcome);
                plan_destroy(plan);
                themes++;
            }
        }
    }
    printf("%zu themes grown with an accompaniment, %zu notes of it held to the hard rules\n", themes, checked);
}

static void test_bad_requests(void) {
    Motive motive = make_motive(&SCENARIOS[0]);
    PlanAccompaniment accompaniment;
    Plan *plan = NULL;
    memset(&accompaniment, 0, sizeof(accompaniment));
    accompaniment.pattern = PLAN_ACCOMPANIMENT_BLOCK;
    accompaniment.texture = -1;

    /* A texture that is not homophonic, a pattern that does not exist, a range with no room. */
    accompaniment.texture = STANDARD_TEXTURE_POLYPHONY;
    GrowRequest request = make_request(&SCENARIOS[0], &motive, accompaniment);
    assert(grow_build_plan_checked(&request, &plan, NULL) == GROW_ERR_BAD_REQUEST && !plan);
    request.accompaniment.texture = -1;
    request.accompaniment.pattern = (PlanAccompanimentPattern)9;
    assert(grow_build_plan_checked(&request, &plan, NULL) == GROW_ERR_BAD_REQUEST && !plan);
    request.accompaniment.pattern = PLAN_ACCOMPANIMENT_BLOCK;
    request.accompaniment.low = 60;
    request.accompaniment.high = 55;
    assert(grow_build_plan_checked(&request, &plan, NULL) == GROW_ERR_BAD_REQUEST && !plan);

    /* Alberti is not written in 6/8. */
    Scenario compound = {"G major 6/8", 7, HARMONY_MODE_MAJOR, 6, 8, "B4:q A4:e G4:e F#4:e D4:e"};
    Motive compound_motive = make_motive(&compound);
    accompaniment.texture = -1;
    accompaniment.pattern = PLAN_ACCOMPANIMENT_ALBERTI;
    request = make_request(&compound, &compound_motive, accompaniment);
    assert(grow_build_plan_checked(&request, &plan, NULL) == GROW_ERR_BAD_REQUEST && !plan);
    request.accompaniment.pattern = PLAN_ACCOMPANIMENT_ANY;
    assert(grow_build_plan_checked(&request, &plan, NULL) == GROW_OK && plan);
    plan_destroy(plan);

    /* Without the request for one, a theme has no inner voice, and the texture stage has nothing to do. */
    request = make_request(&SCENARIOS[0], &motive, accompaniment);
    request.has_accompaniment = false;
    GrowOutcome outcome;
    plan = NULL;
    assert(grow(&request, 1, &plan, &outcome) == GROW_OK);
    size_t notes[3];
    size_t spans[3];
    voice_notes(plan, plan_node_span(plan, test_find_node(plan, "theme")), notes, spans);
    assert(spans[0] == 0 && spans[1] == 0 && spans[2] == 0);
    assert(outcome.records[GROW_STAGE_TEXTURE] != NULL && outcome.records[GROW_STAGE_TEXTURE]->step_count == 0);
    grow_outcome_destroy(&outcome);
    plan_destroy(plan);
}

static const char *const ACCOMPANIMENT_MOTIVES[] = {"C4:e G4:e E4:e G4:e", "D4:e A4:e F4:e"};

static Motive make_accompaniment_motive(const Scenario *scenario, const char *notes, bool accompaniment) {
    Motive motive;
    MotiveOptions options;
    memset(&options, 0, sizeof(options));
    options.knowledge = test_knowledge();
    options.has_meter = true;
    options.meter.beats_per_bar = scenario->beats;
    options.meter.beat_unit = scenario->unit;
    options.has_role = true;
    options.accompaniment = accompaniment;
    assert(motive_from_notes_text(notes, &options, &motive, NULL) == MOTIVE_OK);
    return motive;
}

/*
 * A theme grown over an accompaniment motive: the motive is the node "acc" of the material, the accompaniment is
 * voice 1 alone, it holds the hard rules, and standard-texture hears the theme as homophony: in 158 of the 160
 * measures of the 20 themes when this was written (the two others are a bar the liquidated motive leaves thin), so the
 * baseline is 95%.
 */
static void test_accompaniment_motive(unsigned long last_seed, bool smoke) {
    size_t themes = 0;
    size_t measures = 0;
    size_t heard_measures = 0;
    for (size_t s = 0; s < SCENARIO_COUNT; s++) {
        Motive motive = make_motive(&SCENARIOS[s]);
        Motive accompaniment = make_accompaniment_motive(&SCENARIOS[s], ACCOMPANIMENT_MOTIVES[s], true);
        GrowRequest request = make_request(&SCENARIOS[s], &motive, (PlanAccompaniment){PLAN_ACCOMPANIMENT_ANY, -1, 0, 0, "", ""});
        request.has_accompaniment = false;
        request.accompaniment_motive = &accompaniment;
        for (unsigned long seed = 1; seed <= last_seed; seed++) {
            Plan *plan = NULL;
            GrowOutcome outcome;
            GrowResult result = grow(&request, seed, &plan, &outcome);
            if (result != GROW_OK) {
                fprintf(stderr, "%s, seed %lu: %s (stage %s)\n", SCENARIOS[s].name, seed, grow_result_name(result),
                        grow_stage_name(outcome.stuck_stage));
            }
            assert(result == GROW_OK && !outcome.stuck && outcome.records[GROW_STAGE_TEXTURE] != NULL);
            assert(test_find_node(plan, "acc") != PLAN_NODE_NONE);

            NodeId theme = test_find_node(plan, "theme");
            PlanSpan span = plan_node_span(plan, theme);
            SpelledKey key = test_key_mode(SCENARIOS[s].tonic, SCENARIOS[s].mode);
            assert(check_accompaniment(plan, span, key, PLAN_ACCOMPANIMENT_DEFAULT_LOW, PLAN_ACCOMPANIMENT_DEFAULT_HIGH) > 0);
            size_t notes[3];
            size_t spans[3];
            voice_notes(plan, span, notes, spans);
            assert(notes[0] > 0 && spans[1] == 0 && spans[2] == 0);

            PlanMeter meter = {SCENARIOS[s].beats, SCENARIOS[s].unit, 0};
            TextureHeard heard = texture_heard(plan, span, meter, STANDARD_TEXTURE_HOMOPHONY);
            assert(heard.measures > 0);
            printf("%s, seed %2lu: %zu of %zu measures heard as homophony\n", SCENARIOS[s].name, seed, heard.heard,
                   heard.measures);
            heard_measures += heard.heard;
            measures += heard.measures;
            grow_outcome_destroy(&outcome);
            plan_destroy(plan);
            themes++;
        }
    }
    printf("%zu themes grown over an accompaniment motive, %zu of %zu measures heard as homophony\n", themes,
           heard_measures, measures);
    /* The share heard over the themes is a rate. */
    assert(smoke || heard_measures * 100 >= measures * 95);
}

static void test_accompaniment_motive_requests(void) {
    Motive motive = make_motive(&SCENARIOS[0]);
    Motive melodic = make_accompaniment_motive(&SCENARIOS[0], ACCOMPANIMENT_MOTIVES[0], false);
    Motive accompaniment = make_accompaniment_motive(&SCENARIOS[0], ACCOMPANIMENT_MOTIVES[0], true);
    Plan *plan = NULL;
    GrowRequest request = make_request(&SCENARIOS[0], &motive, (PlanAccompaniment){PLAN_ACCOMPANIMENT_ANY, -1, 0, 0, "", ""});
    request.has_accompaniment = false;

    /* A melodic-role motive is refused; the accompaniment motive is the accompaniment, in the material as "acc". */
    request.accompaniment_motive = &melodic;
    assert(grow_build_plan_checked(&request, &plan, NULL) == GROW_ERR_BAD_REQUEST && !plan);
    request.accompaniment_motive = &accompaniment;
    assert(grow_build_plan_checked(&request, &plan, NULL) == GROW_OK && plan);
    assert(test_find_node(plan, "acc") != PLAN_NODE_NONE && test_find_node(plan, "m0") != PLAN_NODE_NONE);
    plan_destroy(plan);

    /* One longer than a bar, and one together with a voicing, are refused. */
    Motive longer = make_accompaniment_motive(&SCENARIOS[0], "C4:q E4:q G4:q E4:q C4:q", true);
    request.accompaniment_motive = &longer;
    assert(grow_build_plan_checked(&request, &plan, NULL) == GROW_ERR_BAD_REQUEST && !plan);
    request.accompaniment_motive = &accompaniment;
    request.has_voicing = true;
    assert(grow_build_plan_checked(&request, &plan, NULL) == GROW_ERR_BAD_REQUEST && !plan);
}

/*
 * Themes grown to be heard as melody and accompaniment, and whether standard-texture hears them so. The run is held to
 * the baseline it heard at 243bd316 (seeds 1 to SEEDS of the four scenarios): 7 of 20 themes and 125 of 160 measures.
 * It fails when a number falls below its floor and passes when it holds or rises; raise a baseline when a change lifts it.
 * The target, every measure of every theme, is printed and does not gate (R-698).
 */
#define HEARD_FLOOR_THEMES 7
#define HEARD_FLOOR_MEASURES 125

static int test_heard(void) {
    size_t themes = 0;
    size_t heard_all = 0;
    size_t measures = 0;
    size_t heard_measures = 0;
    for (size_t s = 0; s < SCENARIO_COUNT; s++) {
        Motive motive = make_motive(&SCENARIOS[s]);
        PlanAccompaniment accompaniment;
        memset(&accompaniment, 0, sizeof(accompaniment));
        accompaniment.pattern = PLAN_ACCOMPANIMENT_ANY;
        accompaniment.texture = STANDARD_TEXTURE_MELODY_AND_ACCOMPANIMENT;
        GrowRequest request = make_request(&SCENARIOS[s], &motive, accompaniment);
        for (unsigned long seed = 1; seed <= SEEDS; seed++) {
            Plan *plan = NULL;
            GrowOutcome outcome;
            assert(grow(&request, seed, &plan, &outcome) == GROW_OK);
            NodeId theme = test_find_node(plan, "theme");
            PlanMeter meter = {SCENARIOS[s].beats, SCENARIOS[s].unit, 0};
            TextureHeard heard =
                texture_heard(plan, plan_node_span(plan, theme), meter, STANDARD_TEXTURE_MELODY_AND_ACCOMPANIMENT);
            themes++;
            measures += heard.measures;
            heard_measures += heard.heard;
            heard_all += heard.measures > 0 && heard.heard == heard.measures;
            printf("%s, seed %2lu: %zu of %zu measures heard as melody and accompaniment (textures:", SCENARIOS[s].name,
                   seed, heard.heard, heard.measures);
            for (size_t m = 0; m < heard.measures && m < 64; m++) {
                printf(" %s", heard.textures[m] >= 0 ? standard_texture_name((StandardTexture)heard.textures[m]) : "none");
            }
            printf(")\n");
            grow_outcome_destroy(&outcome);
            plan_destroy(plan);
        }
    }
    printf("heard as melody and accompaniment in every measure: %zu of %zu themes (%.1f%%); %zu of %zu measures (%.1f%%)\n",
           heard_all, themes, 100.0 * (double)heard_all / (double)themes, heard_measures, measures,
           100.0 * (double)heard_measures / (double)measures);
    puts("target: every measure of every theme heard as melody and accompaniment (not gating)");
    if (heard_all < HEARD_FLOOR_THEMES || heard_measures < HEARD_FLOOR_MEASURES) {
        printf("test_grow_accompaniment heard: %zu themes and %zu measures, below the baseline %d and %d\n", heard_all,
               heard_measures, HEARD_FLOOR_THEMES, HEARD_FLOOR_MEASURES);
        return 1;
    }
    puts("test_grow_accompaniment heard: ok");
    return 0;
}

/* The octave pulse composes a theme (R-792): on u51 the request's seeds 1 to 8 gave a theme on 0 of 8 before (every candidate refused: a note outside the range)
   and 8 of 8 with the fold. At least 7 of 8 are pinned. */
static const char *const PULSE_REQUEST =
    "{\"schema\": \"ursatz-theme-request\", \"schema_version\": 2, \"into\": \"sentence\", \"key\": \"C\", \"material\": \"minor\","
    " \"meter\": \"4/4\", \"bars\": 8, \"development\": \"blueprint\", \"seed\": %lu,"
    " \"preferences\": {\"blueprint\": {\"candidates\": 1}},"
    " \"motives\": [{\"id\": \"M1\", \"form\": \"full\", \"degrees\": \"5:q. 2:e 1:h 4:q. 3:e 2:h\", \"pickup\": \"0\","
    " \"harmony\": \"I IV@4 V@6\", \"features\": [], \"role\": \"melodic\"}], \"slots\": {\"basic\": \"M1\"},"
    " \"accompaniment\": {\"pattern\": \"michelle.pattern.octave-pulse\"}}";

static void test_octave_pulse_theme(unsigned long seeds) {
    unsigned composed = 0;
    for (unsigned long seed = 1; seed <= seeds; seed++) {
        char request[2048];
        snprintf(request, sizeof request, PULSE_REQUEST, seed);
        ComposerResponse response;
        UrsatzStatus status = composer_api_theme(test_context(), request, NULL, &response);
        composed += status == URSATZ_OK && response.plan_json && strstr(response.plan_json, "michelle.pattern.octave-pulse") != NULL;
        composer_response_destroy(&response);
    }
    printf("octave pulse on u51: %u of %lu seeds composed\n", composed, seeds);
    assert(seeds == 1 ? composed == 1 : composed >= 7);
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "heard") == 0) {
        return test_heard();
    }
    const bool smoke = argc == 2 && strcmp(argv[1], "smoke") == 0;
    if (argc > 1 && !smoke) {
        fprintf(stderr, "usage: test_grow_accompaniment [heard|smoke]\n");
        return 2;
    }
    test_bad_requests();
    test_accompaniment_motive_requests();
    test_hard_rules(smoke ? 1 : SEEDS);
    test_accompaniment_motive(smoke ? 1 : SEEDS, smoke);
    test_octave_pulse_theme(smoke ? 1 : 8);
    puts(smoke ? "test_grow_accompaniment smoke: ok" : "test_grow_accompaniment: ok");
    return 0;
}
