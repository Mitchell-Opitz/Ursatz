#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <model/pitch/pitch_material.h>
#include <theory/tonality/modal_chords.h>

#include "harmony/connect_move.h"
#include "piece/request_chords.h"
#include "support/test_knowledge.h"

/*
 * The connecting move planner (R-796): every row below is what `python3 phases/P71-measure/connect_move.py` prints for the same keys, move and
 * smoothness. Each chord text is read back with request_read_chords in its half's key as the triad the planner chose.
 */

static SpelledKey key_named(int pitch_class, const char *word) {
    return test_key(pitch_class, word);
}

static void join(const ConnectPlan *plan, char *out, size_t size) {
    out[0] = '\0';
    for (size_t bar = 0; bar < plan->bars; bar++) {
        size_t used = strlen(out);
        snprintf(out + used, size - used, "%s%s", bar == 0 ? "" : " ", plan->chords[bar]);
    }
}

/* The root and quality of the chord text read in the key. */
static void read_back(const SpelledKey *key, const char *text, int *root, StandardTonalityTriadQuality *quality) {
    PlanMeter meter = {4, 4, 0};
    cJSON *list = cJSON_CreateArray();
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddNumberToObject(entry, "bar", 1);
    cJSON_AddStringToObject(entry, "text", text);
    cJSON_AddItemToArray(list, entry);
    GivenChord given[4];
    char numerals[4][PLAN_ROMAN_NUMERAL_MAX];
    size_t count = 0;
    UrsatzError error;
    assert(request_read_chords(test_composer_chords(), list, "/chords", "the section", 1, &meter, key, 1, given, numerals, 4, &count, &error) ==
               URSATZ_OK &&
           count == 1);
    assert(composer_given_chord_triad(test_composer_chords(), key, numerals[0], root, quality));
    cJSON_Delete(list);
}

static void expect_triad(const SpelledKey *key, int degree, const char *text) {
    int root;
    StandardTonalityTriadQuality quality;
    read_back(key, text, &root, &quality);
    int wanted_root;
    StandardTonalityTriadQuality wanted;
    assert(pitch_material_triad_on(key->material, degree, &wanted_root, NULL, &wanted));
    assert(root == wanted_root && quality == wanted);
}

/* Plans the move; `expected` is the four chord texts (bars 4) or the eight (bars 8) joined by spaces, NULL for a refusal naming `refusal`. */
static void check(SpelledKey from, SpelledKey to, ConnectMove move, ConnectSmoothness smoothness, size_t bars, const char *expected,
                  const char *refusal) {
    ConnectPlan plan;
    char message[256] = "";
    UrsatzStatus status = connect_move_plan(test_composer_chords(), &from, &to, move, smoothness, bars, &plan, message, sizeof(message));
    if (expected == NULL) {
        if (status != URSATZ_ERR_UNSATISFIABLE || strcmp(message, refusal) != 0) {
            fprintf(stderr, "%s %s: status %d, message '%s', wanted '%s'\n", connect_move_name(move), connect_smoothness_name(smoothness),
                    (int)status, message, refusal);
            assert(false);
        }
        return;
    }
    char joined[160];
    assert(status == URSATZ_OK);
    join(&plan, joined, sizeof(joined));
    if (strcmp(joined, expected) != 0) {
        fprintf(stderr, "%s %s: '%s', wanted '%s'\n", connect_move_name(move), connect_smoothness_name(smoothness), joined, expected);
        assert(false);
    }
    assert(plan.bars == bars && plan.move == move && plan.smoothness == smoothness);
    /* each chord text reads back in its half's key as the triad the planner chose */
    size_t per_chord = bars / 4;
    expect_triad(&from, 1, plan.chords[0]);
    expect_triad(&from, plan.x_degree, plan.chords[per_chord]);
    if (plan.y_dominant) {
        assert(strcmp(plan.chords[2 * per_chord], "V7") == 0 && plan.y_degree == 5);
    } else {
        expect_triad(&to, plan.y_degree, plan.chords[2 * per_chord]);
    }
    assert(strcmp(plan.chords[bars - 1], "V7") == 0);
}

#define ROW(from, to, move, smooth, expected) check(from, to, move, smooth, 4, expected, NULL)

static void test_tritone_rows(void) {
    SpelledKey c = key_named(0, "major");
    SpelledKey f_sharp = key_named(6, "major");
    for (int both = 0; both < 2; both++) {
        SpelledKey from = both ? f_sharp : c;
        SpelledKey to = both ? c : f_sharp;
        const char *share = both ? "F# major and C major share no chord" : "C major and F# major share no chord";
        check(from, to, CONNECT_MOVE_PIVOT, CONNECT_SMOOTH, 4, NULL, share);
        check(from, to, CONNECT_MOVE_PIVOT, CONNECT_ABRUPT, 4, NULL, share);
        ROW(from, to, CONNECT_MOVE_COMMON_TONE, CONNECT_SMOOTH, "I III IV V7");
        ROW(from, to, CONNECT_MOVE_COMMON_TONE, CONNECT_ABRUPT, "I II V7 V7");
        ROW(from, to, CONNECT_MOVE_CHROMATIC, CONNECT_SMOOTH, "I I IV V7");
        ROW(from, to, CONNECT_MOVE_CHROMATIC, CONNECT_ABRUPT, "I I V7 V7");
        ROW(from, to, CONNECT_MOVE_DIRECT, CONNECT_SMOOTH, "I V I V7");
        ROW(from, to, CONNECT_MOVE_DIRECT, CONNECT_ABRUPT, "I V V7 V7");
    }
}

static void test_other_rows(void) {
    SpelledKey c = key_named(0, "major");
    SpelledKey g = key_named(7, "major");
    SpelledKey e = key_named(4, "major");
    SpelledKey f = key_named(5, "major");
    SpelledKey f_sharp = key_named(6, "major");
    SpelledKey e_flat = key_named(3, "major");
    SpelledKey a_minor = key_named(9, "minor");
    SpelledKey e_flat_minor = key_named(3, "minor");
    ROW(c, g, CONNECT_MOVE_PIVOT, CONNECT_SMOOTH, "I VI II V7");
    ROW(g, c, CONNECT_MOVE_PIVOT, CONNECT_SMOOTH, "I II IV V7");
    ROW(c, e, CONNECT_MOVE_COMMON_TONE, CONNECT_SMOOTH, "I VI IV V7");
    ROW(e, c, CONNECT_MOVE_COMMON_TONE, CONNECT_SMOOTH, "I II IV V7");
    ROW(c, e, CONNECT_MOVE_CHROMATIC, CONNECT_SMOOTH, "I V II V7");
    ROW(a_minor, e_flat_minor, CONNECT_MOVE_CHROMATIC, CONNECT_SMOOTH, "I I IV V7");
    ROW(e_flat_minor, a_minor, CONNECT_MOVE_CHROMATIC, CONNECT_SMOOTH, "I I IV V7");
    ROW(f, f_sharp, CONNECT_MOVE_CHROMATIC, CONNECT_SMOOTH, "I II IV V7");
    ROW(c, a_minor, CONNECT_MOVE_PIVOT, CONNECT_SMOOTH, "I II IV V7");
    check(c, e_flat, CONNECT_MOVE_PIVOT, CONNECT_SMOOTH, 4, NULL, "C major and Eb major share no chord");
}

static void test_common_tones(void) {
    ConnectPlan plan;
    char message[128];
    SpelledKey c = key_named(0, "major");
    SpelledKey e = key_named(4, "major");
    assert(connect_move_plan(test_composer_chords(), &c, &e, CONNECT_MOVE_COMMON_TONE, CONNECT_SMOOTH, 4, &plan, message, sizeof(message)) ==
           URSATZ_OK);
    assert(plan.common_count == 2 && plan.common[0] == 4 && plan.common[1] == 9);
    SpelledKey f_sharp = key_named(6, "major");
    assert(connect_move_plan(test_composer_chords(), &c, &f_sharp, CONNECT_MOVE_COMMON_TONE, CONNECT_SMOOTH, 4, &plan, message,
                             sizeof(message)) == URSATZ_OK);
    assert(plan.common_count == 1 && plan.common[0] == 11);
}

static void test_eight_bars(void) {
    SpelledKey c = key_named(0, "major");
    SpelledKey f_sharp = key_named(6, "major");
    check(c, f_sharp, CONNECT_MOVE_CHROMATIC, CONNECT_SMOOTH, 8, "I I I I IV IV V7 V7", NULL);
    check(c, f_sharp, CONNECT_MOVE_DIRECT, CONNECT_ABRUPT, 8, "I I V V V7 V7 V7 V7", NULL);
}

static void test_refusals(void) {
    ConnectPlan plan;
    char message[160];
    SpelledKey c = key_named(0, "major");
    SpelledKey e = key_named(4, "major");
    SpelledKey dorian = key_named(2, "dorian");
    assert(connect_move_plan(test_composer_chords(), &c, &dorian, CONNECT_MOVE_PIVOT, CONNECT_SMOOTH, 4, &plan, message, sizeof(message)) ==
           URSATZ_ERR_UNSATISFIABLE);
    assert(strcmp(message, "a connecting phrase joins major and minor keys") == 0);
    assert(connect_move_plan(test_composer_chords(), &dorian, &c, CONNECT_MOVE_DIRECT, CONNECT_SMOOTH, 4, &plan, message, sizeof(message)) ==
           URSATZ_ERR_UNSATISFIABLE);
    assert(connect_move_plan(test_composer_chords(), &c, &e, CONNECT_MOVE_DIRECT, CONNECT_SMOOTH, 6, &plan, message, sizeof(message)) ==
           URSATZ_ERR_REQUEST);
    assert(connect_move_plan(NULL, &c, &e, CONNECT_MOVE_DIRECT, CONNECT_SMOOTH, 4, &plan, message, sizeof(message)) == URSATZ_ERR_REQUEST);
    /* the refusals of the common tone and chromatic moves name both keys */
    SpelledKey f_sharp = key_named(6, "major");
    ConnectPlan untouched;
    memset(&untouched, 0x5a, sizeof(untouched));
    plan = untouched;
    assert(connect_move_plan(test_composer_chords(), &c, &f_sharp, CONNECT_MOVE_PIVOT, CONNECT_SMOOTH, 4, &plan, message, sizeof(message)) ==
           URSATZ_ERR_UNSATISFIABLE);
    assert(memcmp(&plan, &untouched, sizeof(plan)) == 0);
}

static void test_names(void) {
    ConnectMove move;
    ConnectSmoothness smoothness;
    assert(connect_move_from_name("common-tone", &move) && move == CONNECT_MOVE_COMMON_TONE && strcmp(connect_move_name(move), "common-tone") == 0);
    assert(connect_move_from_name("pivot", &move) && connect_move_from_name("chromatic", &move) && connect_move_from_name("direct", &move));
    assert(!connect_move_from_name("slide", &move) && !connect_move_from_name(NULL, &move));
    assert(connect_smoothness_from_name("abrupt", &smoothness) && smoothness == CONNECT_ABRUPT);
    assert(connect_smoothness_from_name("smooth", &smoothness) && smoothness == CONNECT_SMOOTH && !connect_smoothness_from_name("rough", &smoothness));
    assert(strcmp(connect_smoothness_name(CONNECT_ABRUPT), "abrupt") == 0);
}

static void test_defaults(void) {
    const KnowledgeSnapshot *knowledge = test_knowledge();
    SpelledKey c = key_named(0, "major");
    SpelledKey f_sharp = key_named(6, "major");
    SpelledKey g = key_named(7, "major");
    const Relation *tritone = knowledge_snapshot_relation(knowledge, "omt.relation.tritone");
    const Relation *dominant = knowledge_snapshot_relation(knowledge, "omt.relation.dominant");
    assert(tritone != NULL && dominant != NULL);
    /* the tritone's first move is chromatic, the dominant's pivot; with no relation, pivot, then chromatic, then direct */
    assert(connect_move_default(tritone, test_composer_chords(), &c, &f_sharp, CONNECT_SMOOTH) == CONNECT_MOVE_CHROMATIC);
    assert(connect_move_default(dominant, test_composer_chords(), &c, &g, CONNECT_SMOOTH) == CONNECT_MOVE_PIVOT);
    assert(connect_move_default(NULL, test_composer_chords(), &c, &g, CONNECT_SMOOTH) == CONNECT_MOVE_PIVOT);
    assert(connect_move_default(NULL, test_composer_chords(), &c, &f_sharp, CONNECT_SMOOTH) == CONNECT_MOVE_CHROMATIC);
}

int main(void) {
    test_names();
    test_tritone_rows();
    test_other_rows();
    test_common_tones();
    test_eight_bars();
    test_refusals();
    test_defaults();
    printf("test_connect_move: ok\n");
    return 0;
}
