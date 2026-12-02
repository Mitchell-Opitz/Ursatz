#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plan/plan.h"
#include "plan/plan_edit.h"
#include "plan/plan_json.h"
#include "plan/plan_passes.h"
#include "ursatz_test_knowledge.h"

/*
 * The passes of a plan (R-845) are set and read back, refused outside their limits, round-tripped through the plan file, kept by a
 * clone, and a plan without them writes no member.
 */

static PlanPasses sample(void) {
    PlanPasses passes;
    memset(&passes, 0, sizeof(passes));
    passes.count = 3;
    passes.intro.dynamic = 3;
    passes.intro.rest = (uint64_t)1 << 31;
    passes.rows[0].dynamic = 3;
    passes.rows[0].rest = ((uint64_t)1 << 31) | ((uint64_t)1 << 41);
    passes.rows[1].dynamic = 4;
    passes.rows[1].bass_rest = true;
    passes.rows[2].dynamic = 5;
    passes.rows[2].melody_octave = 1;
    passes.rows[2].bass_octave = -1;
    passes.rows[2].up = (uint64_t)1 << 31;
    passes.rows[2].down = (uint64_t)1 << 2;
    passes.ending.dynamic = 5;
    passes.ending.melody_rest = true;
    return passes;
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

static bool same(const PlanPassArrangement *a, const PlanPassArrangement *b) {
    return a->dynamic == b->dynamic && a->melody_rest == b->melody_rest && a->bass_rest == b->bass_rest && a->rest == b->rest &&
           a->melody_octave == b->melody_octave && a->bass_octave == b->bass_octave && a->up == b->up && a->down == b->down;
}

static bool same_passes(const PlanPasses *a, const PlanPasses *b) {
    if (a->count != b->count || !same(&a->intro, &b->intro) || !same(&a->ending, &b->ending)) {
        return false;
    }
    for (int i = 0; i < a->count; i++) {
        if (!same(&a->rows[i], &b->rows[i])) {
            return false;
        }
    }
    return true;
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

static void test_set_and_refuse(void) {
    Plan *plan = plan_create();
    char *plain = to_text(plan);
    assert(plan_passes(plan) == NULL && strstr(plain, "\"passes\"") == NULL && plan_passes(NULL) == NULL);
    PlanPasses passes = sample();
    assert(plan_set_passes(NULL, &passes) == PLAN_ERR_NULL);
    assert(plan_set_passes(plan, &passes) == PLAN_OK);
    assert(plan_passes(plan) != NULL && plan_passes(plan) != &passes && same_passes(plan_passes(plan), &passes));

    PlanPasses bad = sample();
    bad.count = 0;
    assert(plan_set_passes(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad.count = PLAN_PASSES_MAX + 1;
    assert(plan_set_passes(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad = sample();
    bad.rows[1].dynamic = 7;
    assert(plan_set_passes(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad = sample();
    bad.intro.dynamic = -1;
    assert(plan_set_passes(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad = sample();
    bad.ending.melody_octave = 2;
    assert(plan_set_passes(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad = sample();
    bad.rows[0].bass_octave = -2;
    assert(plan_set_passes(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad = sample();
    bad.rows[2].down = bad.rows[2].up; /* a voice both up and down */
    assert(plan_set_passes(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad = sample();
    bad.rows[0].rest |= 1u; /* voice 0 */
    assert(plan_set_passes(plan, &bad) == PLAN_ERR_BAD_PAYLOAD);
    bad = sample();
    bad.rows[3].dynamic = 99; /* a row past the count is not read */
    assert(plan_set_passes(plan, &bad) == PLAN_OK);
    assert(plan_passes(plan)->rows[3].dynamic == 0);
    assert(plan_set_passes(plan, &passes) == PLAN_OK);

    /* cleared, the plan writes the bytes it wrote without them */
    assert(plan_set_passes(plan, NULL) == PLAN_OK && plan_passes(plan) == NULL);
    char *cleared = to_text(plan);
    assert(strcmp(plain, cleared) == 0);
    free(cleared);
    free(plain);
    plan_destroy(plan);
}

static void test_file_and_clone(void) {
    Plan *plan = plan_create();
    PlanPasses passes = sample();
    assert(plan_set_passes(plan, &passes) == PLAN_OK);
    char *text = to_text(plan);
    assert(strstr(text, "\"passes\": {") != NULL && strstr(text, "\"dynamic\": \"mp\"") != NULL && strstr(text, "\"inner-31\"") != NULL &&
           strstr(text, "\"melody\"") != NULL && strstr(text, "\"bass\"") != NULL);
    Plan *read = NULL;
    PlanJsonError error;
    assert(plan_from_json(test_knowledge(), text, NULL, &read, &error) == PLAN_OK);
    assert(plan_passes(read) != NULL && same_passes(plan_passes(read), &passes));
    char *again = to_text(read);
    assert(strcmp(text, again) == 0);
    free(again);
    plan_destroy(read);

    expect_refused(text, "\"count\": 3", "\"count\": 5", "passes.count");
    expect_refused(text, "\"count\": 3", "\"count\": 2", "passes.rows");
    expect_refused(text, "\"dynamic\": \"mp\"", "\"dynamic\": \"loud\"", "passes.intro.dynamic");
    expect_refused(text, "\"inner-41\"", "\"inner-64\"", "passes.rows[0].rest[1]");
    expect_refused(text, "\"inner-41\"", "\"drums\"", "passes.rows[0].rest[1]");
    expect_refused(text, "\"inner-41\"", "7", "passes.rows[0].rest[1]");
    expect_refused(text, "\"passes\": {", "\"passes\": [], \"x\": {", "passes");

    Plan *copy = NULL;
    assert(plan_clone(plan, &copy) == PLAN_OK);
    assert(plan_passes(copy) != NULL && plan_passes(copy) != plan_passes(plan) && same_passes(plan_passes(copy), &passes));
    plan_destroy(plan); /* the copy outlives the original */
    assert(plan_passes(copy)->rows[2].melody_octave == 1);
    free(text);
    plan_destroy(copy);
}

int main(void) {
    test_set_and_refuse();
    test_file_and_clone();
    printf("ok\n");
    return 0;
}
