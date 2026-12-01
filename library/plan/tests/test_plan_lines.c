#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plan/plan.h"
#include "plan/plan_edit.h"
#include "plan/plan_json.h"
#include "plan/plan_lines.h"
#include "ursatz_test_knowledge.h"

/*
 * The keyboard choices of a plan (R-832) are set and read back, refused outside the enums, round-tripped through the plan file,
 * kept by a clone, and a plan without them writes no member.
 *
 * The lines and the scoring of a plan (R-818, R-819): set and read back, every refusal of the checks, a JSON round trip of both, a
 * clone keeps both, and a plan with neither writes the same bytes as before (the document before and after plan_set_lines(NULL)).
 */

static PlanLines sample_lines(void) {
    PlanLines lines;
    memset(&lines, 0, sizeof(lines));
    lines.count = 2;
    lines.lines[0] = (PlanLine){31, "harmony-line", "harmony line"};
    lines.lines[1] = (PlanLine){32, "counter-melody", "counter-melody"};
    return lines;
}

static PlanScoring sample_parts(void) {
    PlanScoring scoring;
    memset(&scoring, 0, sizeof(scoring));
    scoring.part_count = 2;
    snprintf(scoring.parts[0].id, sizeof(scoring.parts[0].id), "trumpets");
    snprintf(scoring.parts[0].instrument, sizeof(scoring.parts[0].instrument), "general-midi.instrument.trumpet");
    snprintf(scoring.parts[0].name, sizeof(scoring.parts[0].name), "Trumpets");
    scoring.parts[0].line_count = 2;
    snprintf(scoring.parts[0].lines[0], 64, "melody");
    snprintf(scoring.parts[0].lines[1], 64, "inner-31");
    snprintf(scoring.parts[1].id, sizeof(scoring.parts[1].id), "bass");
    snprintf(scoring.parts[1].instrument, sizeof(scoring.parts[1].instrument), "general-midi.instrument.electric-bass");
    scoring.parts[1].line_count = 1;
    snprintf(scoring.parts[1].lines[0], 64, "bass");
    scoring.assign_count = 1;
    snprintf(scoring.assign[0].line, 64, "counter-melody");
    snprintf(scoring.assign[0].part, 64, "trumpets");
    return scoring;
}

static PlanScoring sample_ensemble(void) {
    PlanScoring scoring;
    memset(&scoring, 0, sizeof(scoring));
    snprintf(scoring.ensemble, sizeof(scoring.ensemble), "general-midi.instrument.horn-band");
    return scoring;
}

static char *to_text(const Plan *plan) {
    PlanProducer producer;
    memset(&producer, 0, sizeof(producer));
    snprintf(producer.name, sizeof(producer.name), "test");
    snprintf(producer.version, sizeof(producer.version), "1");
    snprintf(producer.producer_key, sizeof(producer.producer_key), "0123456789abcdef");
    snprintf(producer.composition_key, sizeof(producer.composition_key), "fedcba9876543210");
    snprintf(producer.knowledge_hash, sizeof(producer.knowledge_hash), "00112233aabbccdd");
    PlanJsonError error;
    char *text = plan_to_json(plan, &producer, &error);
    assert(text != NULL);
    return text;
}

static void test_set_and_read(void) {
    Plan *plan = plan_create();
    assert(plan_lines(plan) == NULL && plan_scoring(plan) == NULL);
    PlanLines lines = sample_lines();
    assert(plan_set_lines(plan, &lines) == PLAN_OK);
    const PlanLines *got = plan_lines(plan);
    assert(got != NULL && got != &lines && got->count == 2 && got->lines[0].voice == 31 && strcmp(got->lines[1].role, "counter-melody") == 0);
    PlanScoring scoring = sample_parts();
    assert(plan_set_scoring(plan, &scoring) == PLAN_OK);
    const PlanScoring *scored = plan_scoring(plan);
    assert(scored != NULL && scored->part_count == 2 && scored->ensemble[0] == '\0' && strcmp(scored->parts[0].lines[1], "inner-31") == 0);
    assert(scored->assign_count == 1 && strcmp(scored->assign[0].part, "trumpets") == 0);
    PlanScoring ensemble = sample_ensemble();
    assert(plan_set_scoring(plan, &ensemble) == PLAN_OK && strcmp(plan_scoring(plan)->ensemble, "general-midi.instrument.horn-band") == 0);
    assert(plan_set_lines(plan, NULL) == PLAN_OK && plan_lines(plan) == NULL);
    assert(plan_set_lines(plan, &lines) == PLAN_OK && plan_lines(plan) != NULL);
    PlanLines none;
    memset(&none, 0, sizeof(none));
    assert(plan_set_lines(plan, &none) == PLAN_OK && plan_lines(plan) == NULL);
    assert(plan_set_scoring(plan, NULL) == PLAN_OK && plan_scoring(plan) == NULL);
    assert(plan_set_lines(NULL, &lines) == PLAN_ERR_NULL && plan_set_scoring(NULL, &scoring) == PLAN_ERR_NULL);
    assert(plan_lines(NULL) == NULL && plan_scoring(NULL) == NULL);
    plan_destroy(plan);
}

static void refuse_lines(PlanLines *lines) {
    Plan *plan = plan_create();
    PlanLines good = sample_lines();
    assert(plan_set_lines(plan, &good) == PLAN_OK);
    assert(plan_set_lines(plan, lines) == PLAN_ERR_BAD_PAYLOAD);
    assert(plan_lines(plan)->count == 2 && plan_lines(plan)->lines[0].voice == 31); /* nothing changed */
    plan_destroy(plan);
}

static void refuse_scoring(PlanScoring *scoring) {
    Plan *plan = plan_create();
    PlanScoring good = sample_parts();
    assert(plan_set_scoring(plan, &good) == PLAN_OK);
    assert(plan_set_scoring(plan, scoring) == PLAN_ERR_BAD_PAYLOAD);
    assert(plan_scoring(plan)->part_count == 2);
    plan_destroy(plan);
}

static void test_refusals(void) {
    PlanLines lines = sample_lines();
    lines.lines[0].voice = 0;
    refuse_lines(&lines);
    lines = sample_lines();
    lines.lines[1].voice = 64;
    refuse_lines(&lines);
    lines = sample_lines();
    lines.lines[1].voice = 31; /* used twice */
    refuse_lines(&lines);
    lines = sample_lines();
    snprintf(lines.lines[0].role, sizeof(lines.lines[0].role), "Harmony");
    refuse_lines(&lines);
    snprintf(lines.lines[0].role, sizeof(lines.lines[0].role), "harmony-");
    refuse_lines(&lines);
    snprintf(lines.lines[0].role, sizeof(lines.lines[0].role), "-harmony");
    refuse_lines(&lines);
    snprintf(lines.lines[0].role, sizeof(lines.lines[0].role), "harmony--line");
    refuse_lines(&lines);
    snprintf(lines.lines[0].role, sizeof(lines.lines[0].role), "harmony1");
    refuse_lines(&lines);
    snprintf(lines.lines[0].role, sizeof(lines.lines[0].role), "%s", "");
    refuse_lines(&lines);
    memset(lines.lines[0].role, 'a', sizeof(lines.lines[0].role)); /* 24 characters, no terminator */
    refuse_lines(&lines);
    lines = sample_lines();
    lines.lines[1].name[0] = '\0';
    refuse_lines(&lines);
    lines = sample_lines();
    memset(lines.lines[1].name, 'n', sizeof(lines.lines[1].name));
    refuse_lines(&lines);
    lines = sample_lines();
    lines.count = PLAN_LINES_MAX + 1;
    refuse_lines(&lines);
    /* the longest legal values pass */
    lines = sample_lines();
    memset(lines.lines[0].role, 'a', 23);
    lines.lines[0].role[23] = '\0';
    memset(lines.lines[0].name, 'n', 47);
    lines.lines[0].name[47] = '\0';
    Plan *plan = plan_create();
    assert(plan_set_lines(plan, &lines) == PLAN_OK);
    plan_destroy(plan);

    PlanScoring scoring = sample_parts();
    snprintf(scoring.ensemble, sizeof(scoring.ensemble), "general-midi.instrument.horn-band"); /* both */
    refuse_scoring(&scoring);
    memset(&scoring, 0, sizeof(scoring)); /* neither */
    refuse_scoring(&scoring);
    scoring = sample_parts();
    scoring.part_count = PLAN_SCORING_PARTS_MAX + 1;
    refuse_scoring(&scoring);
    scoring = sample_parts();
    snprintf(scoring.parts[0].id, sizeof(scoring.parts[0].id), "Trumpets");
    refuse_scoring(&scoring);
    snprintf(scoring.parts[0].id, sizeof(scoring.parts[0].id), "1trumpets");
    refuse_scoring(&scoring);
    snprintf(scoring.parts[0].id, sizeof(scoring.parts[0].id), "%s", "");
    refuse_scoring(&scoring);
    scoring = sample_parts();
    scoring.parts[1].instrument[0] = '\0';
    refuse_scoring(&scoring);
    scoring = sample_parts();
    scoring.parts[0].line_count = 0;
    refuse_scoring(&scoring);
    scoring.parts[0].line_count = 17;
    refuse_scoring(&scoring);
    scoring = sample_parts();
    scoring.parts[0].lines[1][0] = '\0';
    refuse_scoring(&scoring);
    scoring = sample_parts();
    memset(scoring.parts[0].name, 'n', sizeof(scoring.parts[0].name)); /* no terminator */
    refuse_scoring(&scoring);
    scoring = sample_parts();
    scoring.assign[0].line[0] = '\0';
    refuse_scoring(&scoring);
    scoring = sample_parts();
    scoring.assign[0].part[0] = '\0';
    refuse_scoring(&scoring);
    scoring = sample_parts();
    scoring.assign_count = PLAN_SCORING_ASSIGN_MAX + 1;
    refuse_scoring(&scoring);
    /* an unnamed part is fine */
    scoring = sample_parts();
    scoring.parts[0].name[0] = '\0';
    plan = plan_create();
    assert(plan_set_scoring(plan, &scoring) == PLAN_OK);
    plan_destroy(plan);
    /* the reason and the place of a refusal */
    char where[96];
    lines = sample_lines();
    lines.lines[1].voice = 31;
    assert(plan_lines_problem(&lines, where, sizeof(where)) != NULL && strcmp(where, "lines[1].voice") == 0);
    scoring = sample_parts();
    scoring.parts[1].lines[0][0] = '\0';
    assert(plan_scoring_problem(&scoring, where, sizeof(where)) != NULL && strcmp(where, "scoring.parts[1].lines[0]") == 0);
}

static void test_round_trip(void) {
    Plan *plan = plan_create();
    PlanLines lines = sample_lines();
    PlanScoring scoring = sample_parts();
    assert(plan_set_lines(plan, &lines) == PLAN_OK && plan_set_scoring(plan, &scoring) == PLAN_OK);
    char *text = to_text(plan);
    const char *lines_at = strstr(text, "\"lines\": [");
    const char *scoring_at = strstr(text, "\"scoring\": {");
    assert(lines_at != NULL && scoring_at != NULL && lines_at < scoring_at && strstr(text, "\"texture\": [") < lines_at);
    assert(strstr(text, "\"role\": \"harmony-line\"") != NULL && strstr(text, "\"assign\": [") != NULL);
    assert(strstr(text, "\"name\": \"Trumpets\"") != NULL);
    Plan *read = NULL;
    PlanJsonError error;
    assert(plan_from_json(test_knowledge(), text, NULL, &read, &error) == PLAN_OK);
    assert(plan_lines(read) != NULL && plan_lines(read)->count == 2 && plan_lines(read)->lines[1].voice == 32);
    assert(plan_scoring(read) != NULL && plan_scoring(read)->part_count == 2 && plan_scoring(read)->parts[1].name[0] == '\0');
    assert(plan_scoring(read)->assign_count == 1);
    char *again = to_text(read);
    assert(strcmp(text, again) == 0);
    free(again);
    plan_destroy(read);
    /* the ensemble form */
    PlanScoring ensemble = sample_ensemble();
    assert(plan_set_scoring(plan, &ensemble) == PLAN_OK);
    free(text);
    text = to_text(plan);
    assert(strstr(text, "\"ensemble\": \"general-midi.instrument.horn-band\"") != NULL && strstr(text, "\"parts\"") == NULL && strstr(text, "\"assign\"") == NULL);
    assert(plan_from_json(test_knowledge(), text, NULL, &read, &error) == PLAN_OK);
    assert(strcmp(plan_scoring(read)->ensemble, "general-midi.instrument.horn-band") == 0 && plan_scoring(read)->part_count == 0);
    plan_destroy(read);
    free(text);
    /* the ensemble with assignments */
    snprintf(ensemble.assign[0].line, 64, "harmony-line");
    snprintf(ensemble.assign[0].part, 64, "trumpets");
    ensemble.assign_count = 1;
    assert(plan_set_scoring(plan, &ensemble) == PLAN_OK);
    text = to_text(plan);
    assert(plan_from_json(test_knowledge(), text, NULL, &read, &error) == PLAN_OK && plan_scoring(read)->assign_count == 1);
    plan_destroy(read);
    free(text);
    plan_destroy(plan);
}

static void expect_refused(const char *text, const char *from, const char *to, const char *path) {
    const char *at = strstr(text, from);
    assert(at != NULL);
    size_t before = (size_t)(at - text);
    char *bad = malloc(strlen(text) + strlen(to) + 1);
    memcpy(bad, text, before);
    strcpy(bad + before, to);
    strcpy(bad + before + strlen(to), at + strlen(from));
    Plan *plan = NULL;
    PlanJsonError error;
    PlanResult result = plan_from_json(test_knowledge(), bad, NULL, &plan, &error);
    if (result == PLAN_OK || strcmp(error.path, path) != 0) {
        fprintf(stderr, "expected a refusal at %s, got %d at '%s': %s\n", path, (int)result, error.path, error.message);
        assert(false);
    }
    assert(plan == NULL);
    free(bad);
}

static void test_refused_files(void) {
    Plan *plan = plan_create();
    PlanLines lines = sample_lines();
    PlanScoring scoring = sample_parts();
    assert(plan_set_lines(plan, &lines) == PLAN_OK && plan_set_scoring(plan, &scoring) == PLAN_OK);
    char *text = to_text(plan);
    expect_refused(text, "\"voice\": 32", "\"voice\": 31", "lines[1].voice");
    expect_refused(text, "\"voice\": 32", "\"voice\": 99", "lines[1].voice");
    expect_refused(text, "\"role\": \"harmony-line\"", "\"role\": \"Harmony\"", "lines[0].role");
    expect_refused(text, "\"role\": \"harmony-line\"", "\"role\": 4", "lines[0].role");
    expect_refused(text, "\"id\": \"trumpets\"", "\"id\": \"Trumpets\"", "scoring.parts[0].id");
    expect_refused(text, "\"instrument\": \"general-midi.instrument.electric-bass\"", "\"instrument\": \"\"", "scoring.parts[1].instrument");
    expect_refused(text, "\"line\": \"counter-melody\"", "\"line\": \"\"", "scoring.assign[0].line");
    expect_refused(text, "\"inner-31\"", "7", "scoring.parts[0].lines[1]");
    free(text);
    plan_destroy(plan);
}

static void test_clone_and_plain(void) {
    Plan *plan = plan_create();
    char *plain = to_text(plan);
    assert(strstr(plain, "\"lines\"") == NULL && strstr(plain, "\"scoring\"") == NULL);
    PlanLines lines = sample_lines();
    PlanScoring scoring = sample_parts();
    assert(plan_set_lines(plan, &lines) == PLAN_OK && plan_set_scoring(plan, &scoring) == PLAN_OK);
    Plan *copy = NULL;
    assert(plan_clone(plan, &copy) == PLAN_OK);
    assert(plan_lines(copy) != NULL && plan_lines(copy) != plan_lines(plan) && plan_lines(copy)->count == 2);
    assert(plan_scoring(copy) != NULL && plan_scoring(copy) != plan_scoring(plan) && plan_scoring(copy)->part_count == 2);
    char *left = to_text(plan), *right = to_text(copy);
    assert(strcmp(left, right) == 0);
    free(left);
    free(right);
    plan_destroy(plan); /* the copy outlives the original */
    assert(strcmp(plan_lines(copy)->lines[1].name, "counter-melody") == 0);
    /* a plan without them: the document before and after clearing is the same */
    assert(plan_set_lines(copy, NULL) == PLAN_OK && plan_set_scoring(copy, NULL) == PLAN_OK);
    char *cleared = to_text(copy);
    assert(strcmp(plain, cleared) == 0);
    free(cleared);
    free(plain);
    plan_destroy(copy);
}

static void test_keyboard(void) {
    Plan *plan = plan_create();
    char *plain = to_text(plan);
    assert(plan_keyboard(plan) == NULL && strstr(plain, "\"keyboard\"") == NULL);
    PlanKeyboard keyboard = {PLAN_KEYBOARD_HANDS_LINES, PLAN_KEYBOARD_PEDAL_CHORDS};
    assert(plan_set_keyboard(NULL, &keyboard) == PLAN_ERR_NULL);
    assert(plan_set_keyboard(plan, &keyboard) == PLAN_OK);
    assert(plan_keyboard(plan) != NULL && plan_keyboard(plan) != &keyboard);
    assert(plan_keyboard(plan)->hands == PLAN_KEYBOARD_HANDS_LINES && plan_keyboard(plan)->pedal == PLAN_KEYBOARD_PEDAL_CHORDS);
    assert(plan_keyboard(NULL) == NULL);

    /* a value outside the enums is refused and nothing changes */
    PlanKeyboard bad = {(PlanKeyboardHands)2, PLAN_KEYBOARD_PEDAL_NONE};
    assert(plan_set_keyboard(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad = (PlanKeyboard){PLAN_KEYBOARD_HANDS_FIT, (PlanKeyboardPedal)3};
    assert(plan_set_keyboard(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad = (PlanKeyboard){(PlanKeyboardHands)-1, PLAN_KEYBOARD_PEDAL_NONE};
    assert(plan_set_keyboard(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    assert(plan_keyboard(plan)->hands == PLAN_KEYBOARD_HANDS_LINES && plan_keyboard(plan)->pedal == PLAN_KEYBOARD_PEDAL_CHORDS);

    /* the plan file writes both words and reads them back byte for byte */
    char *text = to_text(plan);
    assert(strstr(text, "\"keyboard\": {") != NULL && strstr(text, "\"hands\": \"lines\"") != NULL &&
           strstr(text, "\"pedal\": \"chords\"") != NULL);
    Plan *read = NULL;
    PlanJsonError error;
    assert(plan_from_json(test_knowledge(), text, NULL, &read, &error) == PLAN_OK);
    assert(plan_keyboard(read) != NULL && plan_keyboard(read)->hands == PLAN_KEYBOARD_HANDS_LINES &&
           plan_keyboard(read)->pedal == PLAN_KEYBOARD_PEDAL_CHORDS);
    char *again = to_text(read);
    assert(strcmp(text, again) == 0);
    free(again);
    plan_destroy(read);

    /* a file with a word the plan does not know, or a member missing, is refused at the member */
    expect_refused(text, "\"hands\": \"lines\"", "\"hands\": \"both\"", "keyboard.hands");
    expect_refused(text, "\"pedal\": \"chords\"", "\"pedal\": 3", "keyboard.pedal");
    expect_refused(text, "\"pedal\": \"chords\"", "\"damper\": \"chords\"", "keyboard.pedal");
    expect_refused(text, "\"keyboard\": {", "\"keyboard\": [], \"x\": {", "keyboard");

    /* every pair of words survives the file */
    for (int hands = 0; hands < 2; hands++) {
        for (int pedal = 0; pedal < 3; pedal++) {
            PlanKeyboard each = {(PlanKeyboardHands)hands, (PlanKeyboardPedal)pedal};
            assert(plan_set_keyboard(plan, &each) == PLAN_OK);
            char *one = to_text(plan);
            assert(plan_from_json(test_knowledge(), one, NULL, &read, &error) == PLAN_OK);
            assert(plan_keyboard(read)->hands == each.hands && plan_keyboard(read)->pedal == each.pedal);
            plan_destroy(read);
            free(one);
        }
    }

    /* a clone keeps it and outlives the original */
    Plan *copy = NULL;
    assert(plan_clone(plan, &copy) == PLAN_OK);
    assert(plan_keyboard(copy) != NULL && plan_keyboard(copy) != plan_keyboard(plan));
    assert(plan_keyboard(copy)->hands == PLAN_KEYBOARD_HANDS_FIT && plan_keyboard(copy)->pedal == PLAN_KEYBOARD_PEDAL_PATTERN);
    plan_destroy(plan);
    assert(plan_keyboard(copy)->pedal == PLAN_KEYBOARD_PEDAL_PATTERN);

    /* cleared, the plan writes the bytes it wrote before */
    assert(plan_set_keyboard(copy, NULL) == PLAN_OK && plan_keyboard(copy) == NULL);
    char *cleared = to_text(copy);
    assert(strcmp(plain, cleared) == 0);
    free(cleared);
    free(plain);
    free(text);
    plan_destroy(copy);
}

int main(void) {
    test_keyboard();
    test_set_and_read();
    test_refusals();
    test_round_trip();
    test_refused_files();
    test_clone_and_plain();
    puts("plan_lines: all tests passed");
    return 0;
}
