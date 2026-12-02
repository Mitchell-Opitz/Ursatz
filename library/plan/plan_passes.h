#ifndef URSATZ_PLAN_PLAN_PASSES_H
#define URSATZ_PLAN_PLAN_PASSES_H

#include <stdbool.h>
#include <stdint.h>

#include "plan/plan.h"

/*
 * The passes of a game loop (R-845): how the loop is played when its body repeats. A plan with passes is performed as the intro once,
 * the body `count` times and the ending once, each step with its own arrangement: the level its notes are played at (a dynamic, 0 for
 * the sections' own), the lines that rest and the lines moved an octave. A line is the melody, the bass or an inner voice 1 to 63; the
 * bit v of `rest`, `up` and `down` is inner voice v (bit 0 is never set). The plan stores the passes and its file writes them; the
 * Composer reads the request's `passes` into them and performs them (piece_passes.c). A plan without them is played as before.
 */

#define PLAN_PASSES_MAX 4

typedef struct {
    int dynamic;            /* 0 none, 1 pp to 6 ff */
    bool melody_rest, bass_rest;
    uint64_t rest;          /* bit v: inner voice v rests (1 to 63) */
    int melody_octave, bass_octave; /* -1, 0 or 1: moved an octave down or up */
    uint64_t up, down;      /* inner voices moved an octave up, down */
} PlanPassArrangement;

typedef struct {
    int count; /* the passes of the body, 1 to PLAN_PASSES_MAX */
    PlanPassArrangement intro;
    PlanPassArrangement rows[PLAN_PASSES_MAX]; /* the first `count` are used */
    PlanPassArrangement ending;
} PlanPasses;

/*
 * Sets the plan's passes; NULL clears them. PLAN_ERR_BAD_PAYLOAD (nothing changed) for a count outside 1 to PLAN_PASSES_MAX, a dynamic
 * outside 0 to 6, an octave outside -1 to 1, a voice bit 0 or both up and down.
 */
PlanResult plan_set_passes(Plan *plan, const PlanPasses *passes);
const PlanPasses *plan_passes(const Plan *plan); /* NULL when the plan has none */

#endif
