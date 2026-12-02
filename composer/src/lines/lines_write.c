#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <plan/plan_state.h>
#include <ursatz_composer/counterpoint.h>
#include <ursatz_composer/fill_rng.h>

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

/* Adds a row to the plan's lines table, replacing the row of the same voice. */
static PlanResult add_table_row(Plan *plan, int voice, const char *role, const char *name) {
    PlanLines table;
    memset(&table, 0, sizeof(table));
    if (plan_lines(plan) != NULL) {
        table = *plan_lines(plan);
    }
    size_t at = table.count;
    for (size_t i = 0; i < table.count; i++) {
        if (table.lines[i].voice == voice) {
            at = i;
        }
    }
    if (at == table.count) {
        if (table.count == PLAN_LINES_MAX) {
            return PLAN_ERR_BAD_PAYLOAD;
        }
        table.count++;
    }
    table.lines[at].voice = voice;
    snprintf(table.lines[at].role, sizeof(table.lines[at].role), "%s", role);
    snprintf(table.lines[at].name, sizeof(table.lines[at].name), "%s", name);
    return plan_set_lines(plan, &table);
}

PlanResult lines_write(Plan *plan, const LinesRequest *request, const ComposerChords *chords, unsigned long seed, Rational from, Rational to,
                       LinesReport *report) {
    if (report != NULL) {
        memset(report, 0, sizeof(*report));
    }
    if (plan == NULL || request == NULL || chords == NULL || (!request->has_harmony && !request->has_counter && request->layer_count == 0 && !request->has_drums)) {
        return plan == NULL ? PLAN_ERR_NULL : PLAN_OK;
    }
    LinesContext context;
    if (!lines_read(plan, chords, from, to, &context)) {
        return PLAN_ERR_BAD_PAYLOAD; /* a plan with no melody, section or meter has nothing to write against */
    }
    LinesReport local;
    memset(&local, 0, sizeof(local));
    PlanResult result = PLAN_OK;
    FillRng rng;
    fill_rng_seed(&rng, seed ^ 0x6c696e6573UL);
    if (request->layer_count > 0) {
        /* The layers go first: the harmony line and the counter-melody are written against the bass they figure. */
        local.layer_count = request->layer_count;
        result = layers_write(plan, &context, chords, request->layers, request->layer_count, &rng, local.layers, from, to);
        lines_context_free(&context);
        if (result == PLAN_OK && !lines_read(plan, chords, from, to, &context)) {
            result = PLAN_ERR_BAD_PAYLOAD;
        }
        if (result != PLAN_OK) {
            if (report != NULL) {
                *report = local;
            }
            return result;
        }
    }
    if (request->has_harmony) {
        local.has_harmony = true;
        result = harmony_line_write(plan, &context, &request->harmony, &local.harmony);
        if (result == PLAN_OK) {
            result = add_table_row(plan, LINES_VOICE_HARMONY, "harmony-line", "harmony line");
        }
    }
    if (result == PLAN_OK && request->has_counter) {
        local.has_counter = true;
        if (!counter_melody_write(plan, &context, request->counter_side, &rng, &local.counter)) {
            result = PLAN_ERR_BAD_PAYLOAD;
        }
        if (result == PLAN_OK) {
            result = add_table_row(plan, LINES_VOICE_COUNTER, "counter-melody", "counter-melody");
        }
    }
    if (result == PLAN_OK && request->has_drums) {
        local.has_drums = true;
        result = drums_write(plan, &context, chords, request->groove, &local.drums);
    }
    lines_context_free(&context);
    if (report != NULL) {
        *report = local;
    }
    return result;
}
