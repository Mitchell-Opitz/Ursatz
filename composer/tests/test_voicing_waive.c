#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <plan/plan_constraint.h>
#include <ursatz_composer/fill_loop.h>
#include <plan/plan_json.h>
#include <plan/plan_state.h>
#include <ursatz_composer/voicing.h>

#include "accompaniment_check.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "texture/voicing_internal.h"

/*
 * texture.waive (P73 B9, R-793): the voicing checks the stage can skip. A connection of two voicings with parallel fifths between the tenor and the bass
 * (I to V in C major, C5 E4 G3 C3 to G4 B3 D3 G2) is refused without the waive and held with parallel-fifths waived, and the other four checks are still
 * made for it; waiving one check does not waive the others. Without a waive the operator voices the progressions of test_voicing as it did: the same seed
 * gives the same plan whether the registry is given no parameters or the defaults.
 */

#define CHORDS 4

typedef struct {
    const char *name;
    TestKeySpec key;
    const char *numeral[CHORDS];
    int bass[CHORDS];
    int melody[CHORDS];
} Progression;

/* I V V V in C major over the bass C2 G1 G1 G1 (the later chords repeat the second: the test asks about the first connection). */
static const Progression PROGRESSION = {"I V V V in C major",
                                         {PITCH_LETTER_C, 0, HARMONY_MODE_MAJOR},
                                         {"I", "V", "V", "V"},
                                         {48, 43, 43, 43},
                                         {72, 67, 67, 67}};

typedef struct {
    Plan *plan;
    NodeId owner;
    PlanSpan span;
    LaneSpanId alto;
} Piece;

static Rational fraction(long num, unsigned long den) {
    Rational time;
    assert(rational_make(num, den, &time) == RATIONAL_OK);
    return time;
}

static Piece build(const Progression *progression, bool write_soprano) {
    Piece piece;
    Rational bar = fraction(1, 1);
    PlanSpan all = {fraction(0, 1), fraction(CHORDS, 1)};
    PlanLanePayload payload;
    PlanNote notes[CHORDS];
    LaneSpanId id;
    memset(notes, 0, sizeof(notes));
    memset(&piece, 0, sizeof(piece));
    piece.plan = plan_create();
    assert(plan_add_node(piece.plan, PLAN_NODE_NONE, PLAN_NODE_FORM, all, "form", &piece.owner) == PLAN_OK);
    piece.span = all;
    memset(&payload, 0, sizeof(payload));
    payload.meter.beats_per_bar = 4;
    payload.meter.beat_unit = 4;
    assert(plan_add_lane_span(piece.plan, piece.owner, PLAN_LANE_METER, 0, all, &payload, &id) == PLAN_OK);
    assert(plan_lane_span_set_state(piece.plan, id, PLAN_STATE_GIVEN) == PLAN_OK);
    memset(&payload, 0, sizeof(payload));
    payload.region = test_key_of(progression->key);
    assert(plan_add_lane_span(piece.plan, piece.owner, PLAN_LANE_REGION, 0, all, &payload, &id) == PLAN_OK);
    assert(plan_lane_span_set_state(piece.plan, id, PLAN_STATE_GIVEN) == PLAN_OK);
    for (size_t b = 0; b < CHORDS; b++) {
        PlanSpan span = {fraction((long)b, 1), bar};
        memset(&payload, 0, sizeof(payload));
        strcpy(payload.harmony.roman_numeral, progression->numeral[b]);
        payload.harmony.has_function = false;
        assert(plan_add_lane_span(piece.plan, piece.owner, PLAN_LANE_HARMONY, 0, span, &payload, &id) == PLAN_OK);
        assert(plan_lane_span_set_state(piece.plan, id, PLAN_STATE_REALIZED) == PLAN_OK);
        memset(&payload, 0, sizeof(payload));
        notes[0].midi = progression->bass[b];
        notes[0].spelled = false;
        notes[0].offset = fraction(0, 1);
        notes[0].duration = bar;
        payload.notes.notes = notes;
        payload.notes.note_count = 1;
        assert(plan_add_lane_span(piece.plan, piece.owner, PLAN_LANE_BASS, 0, span, &payload, &id) == PLAN_OK);
        assert(plan_lane_span_set_state(piece.plan, id, PLAN_STATE_REALIZED) == PLAN_OK);
        if (!write_soprano) {
            notes[0].midi = progression->melody[b];
            notes[0].spelled = false;
            assert(plan_add_lane_span(piece.plan, piece.owner, PLAN_LANE_MELODY, 0, span, &payload, &id) == PLAN_OK);
            assert(plan_lane_span_set_state(piece.plan, id, PLAN_STATE_REALIZED) == PLAN_OK);
        }
    }
    assert(plan_node_set_state(piece.plan, piece.owner, PLAN_STATE_GIVEN) == PLAN_OK);

    /* The open spans: the melody when the voicing writes it, the tenor, and the alto with the constraint. */
    if (write_soprano) {
        PlanNote note = plan_note(60, fraction(0, 1), all.length);
        memset(&payload, 0, sizeof(payload));
        payload.notes.notes = &note;
        payload.notes.note_count = 1;
        assert(plan_add_lane_span(piece.plan, piece.owner, PLAN_LANE_MELODY, 0, all, &payload, &id) == PLAN_OK);
    }
    for (int voice = 2; voice >= 1; voice--) {
        PlanNote note = plan_note(55, fraction(0, 1), all.length);
        memset(&payload, 0, sizeof(payload));
        payload.notes.notes = &note;
        payload.notes.note_count = 1;
        assert(plan_add_lane_span(piece.plan, piece.owner, PLAN_LANE_INNER_VOICE, voice, all, &payload, &id) == PLAN_OK);
        if (voice == 1) {
            PlanConstraint constraint;
            memset(&constraint, 0, sizeof(constraint));
            constraint.kind = PLAN_CONSTRAINT_VOICING;
            constraint.params.voicing.write_soprano = write_soprano;
            assert(plan_lane_span_add_constraint(piece.plan, id, &constraint) == PLAN_OK);
            piece.alto = id;
        }
    }
    return piece;
}

static FillOutcome voice(Plan *plan, unsigned long seed, const VoicingParams *params) {
    FillOperatorRegistry *registry = fill_registry_create();
    FillConfig config;
    FillOutcome outcome;
    memset(&config, 0, sizeof(config));
    config.seed = seed;
    config.checker = voicing_checker;
    assert(registry && voicing_register(registry, params, test_composer_chords()) == FILL_OK);
    assert(fill_run(plan, registry, &config, &outcome, NULL) == FILL_OK);
    fill_registry_destroy(registry);
    return outcome;
}


/* The connection of chord 1 to chord 0 of the progression under the given params: true when held, why names the rule it breaks. */
static bool connection(const VoicingParams *params, const int from[4], const int to[4], const char **why) {
    Piece piece = build(&PROGRESSION, false);
    VoicingContext *context = calloc(1, sizeof(*context));
    assert(context && voicing_read(piece.plan, piece.alto, test_composer_chords(), context));
    *why = NULL;
    bool held = voicing_connection_ok(context, params, 1, from, to, why);
    voicing_context_free(context);
    free(context);
    plan_destroy(piece.plan);
    return held;
}

static void test_waived_checks(void) {
    static const int FROM[4] = {72, 64, 55, 48}; /* C5 E4 G3 C3 */
    static const int TO[4] = {67, 59, 50, 43};   /* G4 B3 D3 G2: the tenor and the bass fall a fifth together */
    const char *why = NULL;
    VoicingParams params = voicing_params_default();
    assert(params.waive == 0);
    assert(!connection(NULL, FROM, TO, &why) && strcmp(why, "parallel fifths") == 0);
    assert(!connection(&params, FROM, TO, &why) && strcmp(why, "parallel fifths") == 0);
    params.waive = 1u << VOICING_RULE_PARALLEL_FIFTHS;
    assert(connection(&params, FROM, TO, &why));
    /* waiving another check leaves this one refused */
    params.waive = (1u << VOICING_RULE_PARALLEL_OCTAVES) | (1u << VOICING_RULE_DIRECT_PERFECTS) | (1u << VOICING_RULE_SEVENTH_RESOLVES) |
                   (1u << VOICING_RULE_LEADING_TONE_RESOLVES);
    assert(!connection(&params, FROM, TO, &why) && strcmp(why, "parallel fifths") == 0);
    /* parallel octaves: the alto and the tenor an octave apart, both rising a minor third (E4 and E3 to G4 and G3, the bass falling a fourth) */
    static const int OCTAVES_FROM[4] = {72, 64, 52, 48};
    static const int OCTAVES_TO[4] = {74, 67, 55, 43};
    params.waive = 0;
    assert(!connection(&params, OCTAVES_FROM, OCTAVES_TO, &why) && strcmp(why, "parallel octaves") == 0);
    params.waive = 1u << VOICING_RULE_PARALLEL_OCTAVES;
    assert(connection(&params, OCTAVES_FROM, OCTAVES_TO, &why));
}

static void test_names(void) {
    assert(VOICING_RULE_COUNT == 5);
    static const char *const NAMES[VOICING_RULE_COUNT] = {"parallel-fifths", "parallel-octaves", "direct-perfects", "seventh-resolves", "leading-tone-resolves"};
    for (unsigned rule = 0; rule < VOICING_RULE_COUNT; rule++) {
        VoicingRule found = VOICING_RULE_COUNT;
        assert(strcmp(voicing_rule_name((VoicingRule)rule), NAMES[rule]) == 0 && voicing_rule_find(NAMES[rule], &found) && found == (VoicingRule)rule);
    }
    VoicingRule untouched = VOICING_RULE_DIRECT_PERFECTS;
    assert(voicing_rule_name(VOICING_RULE_COUNT) == NULL && !voicing_rule_find("range", &untouched) && !voicing_rule_find(NULL, &untouched) && untouched == VOICING_RULE_DIRECT_PERFECTS);
}

/* No waive: the same plan whether the registry is given no parameters or the defaults, and the voicing is complete. */
static void test_nothing_waived(void) {
    static const Progression CASE = {"I IV V I in C major", {PITCH_LETTER_C, 0, HARMONY_MODE_MAJOR}, {"I", "IV", "V", "I"}, {48, 41, 43, 48}, {76, 72, 71, 72}};
    VoicingParams defaults = voicing_params_default();
    for (unsigned long seed = 1; seed <= 3; seed++) {
        Piece plain = build(&CASE, false);
        Piece with_defaults = build(&CASE, false);
        FillOutcome a = voice(plain.plan, seed, NULL);
        FillOutcome b = voice(with_defaults.plan, seed, &defaults);
        assert(a.status == FILL_STATUS_COMPLETE && b.status == FILL_STATUS_COMPLETE);
        char *first = plan_to_json(plain.plan, test_plan_producer(), NULL);
        char *second = plan_to_json(with_defaults.plan, test_plan_producer(), NULL);
        assert(first && second && strcmp(first, second) == 0);
        free(first);
        free(second);
        fill_outcome_destroy(&a);
        fill_outcome_destroy(&b);
        plan_destroy(plain.plan);
        plan_destroy(with_defaults.plan);
    }
}

int main(void) {
    test_names();
    test_waived_checks();
    test_nothing_waived();
    printf("test_voicing_waive: ok\n");
    return 0;
}
