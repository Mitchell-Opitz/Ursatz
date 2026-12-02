#include "plan/plan_passes.h"

#include <stdlib.h>
#include <string.h>

#include "plan/plan_internal.h"

static bool arrangement_valid(const PlanPassArrangement *a) {
    return a->dynamic >= 0 && a->dynamic <= 6 && a->melody_octave >= -1 && a->melody_octave <= 1 && a->bass_octave >= -1 && a->bass_octave <= 1 &&
           ((a->rest | a->up | a->down) & 1u) == 0 && (a->up & a->down) == 0;
}

PlanResult plan_set_passes(Plan *plan, const PlanPasses *passes) {
    if (!plan) {
        return PLAN_ERR_NULL;
    }
    if (!passes) {
        free(plan->passes);
        plan->passes = NULL;
        return PLAN_OK;
    }
    if (passes->count < 1 || passes->count > PLAN_PASSES_MAX || !arrangement_valid(&passes->intro) || !arrangement_valid(&passes->ending)) {
        return PLAN_ERR_BAD_PAYLOAD;
    }
    for (int i = 0; i < passes->count; i++) {
        if (!arrangement_valid(&passes->rows[i])) {
            return PLAN_ERR_BAD_PAYLOAD;
        }
    }
    PlanPasses *copy = (PlanPasses *)calloc(1, sizeof(*copy));
    if (!copy) {
        return PLAN_ERR_ALLOC;
    }
    copy->count = passes->count;
    copy->intro = passes->intro;
    copy->ending = passes->ending;
    memcpy(copy->rows, passes->rows, sizeof(passes->rows[0]) * (size_t)passes->count);
    free(plan->passes);
    plan->passes = copy;
    return PLAN_OK;
}

const PlanPasses *plan_passes(const Plan *plan) {
    return plan ? plan->passes : NULL;
}
