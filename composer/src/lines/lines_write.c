#include <stdlib.h>
#include <string.h>

#include <plan/plan_state.h>

#include "lines/lines_internal.h"
#include "util/position.h"

long long lines_bar_of(const LinesContext *context, Rational at) {
    return position_floor_units(at, context->bar) + 1;
}

PlanResult lines_add_voice_spans(Plan *plan, const LinesContext *context, int voice, const LinesWritten *written, size_t count) {
    PlanNote *notes = count > 0 ? (PlanNote *)malloc(count * sizeof(PlanNote)) : NULL;
    if (count > 0 && notes == NULL) {
        return PLAN_ERR_ALLOC;
    }
    PlanResult result = PLAN_OK;
    for (size_t s = 0; result == PLAN_OK && s < context->melody_span_count; s++) {
        const LinesMelodySpan *span = &context->melody_spans[s];
        size_t n = 0;
        for (size_t i = 0; i < count; i++) {
            if (written[i].span == s) {
                notes[n++] = plan_note(written[i].midi, position_sub(written[i].onset, span->range.start), written[i].duration);
            }
        }
        if (n == 0) {
            continue; /* a span with no note of the line gets none */
        }
        PlanLanePayload payload;
        memset(&payload, 0, sizeof(payload));
        payload.notes.notes = notes;
        payload.notes.note_count = n;
        LaneSpanId id;
        result = plan_add_lane_span(plan, span->owner, PLAN_LANE_INNER_VOICE, voice, span->range, &payload, &id);
        if (result == PLAN_OK) {
            result = plan_lane_span_set_state(plan, id, PLAN_STATE_REALIZED);
        }
    }
    free(notes);
    return result;
}
