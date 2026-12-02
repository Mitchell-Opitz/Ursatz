#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <plan/plan_state.h>
#include <theory/knowledge/knowledge_snapshot.h>
#include <theory/knowledge/percussion_map.h>

#include "lines/lines_internal.h"
#include "util/position.h"

/*
 * The drums (R-823): for each section that is not material, each bar from its start gets the groove's rows (the section's last bar the fill rows, when the
 * groove has them): each `x` is a note of its drum's General MIDI key on the unit's start, one grid unit long. Each drum is an inner voice over the
 * section, owned by the section node, numbered LINES_VOICE_DRUMS plus the drum's index among the drums of the entry (rows and fill) in key order.
 */

#define DRUMS_MAX (2 * PATTERN_GROOVE_ROWS_MAX)

/* The distinct keys of the rows and the fill, ascending. */
static size_t drum_keys(const PatternGroove *groove, int *keys) {
    size_t count = 0;
    for (size_t i = 0; i < groove->row_count + groove->fill_count; i++) {
        int key = i < groove->row_count ? groove->rows[i].key : groove->fill[i - groove->row_count].key;
        bool seen = false;
        for (size_t k = 0; k < count; k++) {
            seen = seen || keys[k] == key;
        }
        if (!seen) {
            size_t at = count++;
            while (at > 0 && keys[at - 1] > key) {
                keys[at] = keys[at - 1];
                at--;
            }
            keys[at] = key;
        }
    }
    return count;
}

static const char *hits_of(const PatternGrooveRow *rows, size_t count, int key) {
    for (size_t i = 0; i < count; i++) {
        if (rows[i].key == key) {
            return rows[i].hits;
        }
    }
    return NULL;
}

PlanResult drums_write(Plan *plan, const LinesContext *context, const ComposerChords *chords, const char *groove_id, LinesDrumsReport *report) {
    memset(report, 0, sizeof(*report));
    snprintf(report->groove, sizeof(report->groove), "%s", groove_id);
    const PatternEntry *entry = knowledge_snapshot_groove(chords->knowledge, groove_id);
    if (entry == NULL || entry->groove.beats_per_bar != context->beats_per_bar || entry->groove.beat_unit != context->beat_unit) {
        return PLAN_ERR_BAD_PAYLOAD;
    }
    const PatternGroove *groove = &entry->groove;
    int keys[DRUMS_MAX];
    size_t drums = drum_keys(groove, keys);
    Rational unit = (Rational){1, groove->sixteenth ? 16 : 8};
    PlanNote *notes = (PlanNote *)malloc(1024 * sizeof(PlanNote));
    if (notes == NULL) {
        return PLAN_ERR_ALLOC;
    }
    PlanLines table;
    memset(&table, 0, sizeof(table));
    if (plan_lines(plan) != NULL) {
        table = *plan_lines(plan);
    }
    PlanResult result = PLAN_OK;
    for (size_t s = 0; result == PLAN_OK && s < context->section_count; s++) {
        const LinesSection *section = &context->sections[s];
        long long bars = position_floor_units(section->span.length, context->bar);
        for (size_t d = 0; result == PLAN_OK && d < drums; d++) {
            size_t count = 0;
            for (long long bar = 0; bar < bars && count < 1000; bar++) {
                Rational bar_start = position_mul(context->bar, bar);
                bool last = bar == bars - 1 && groove->fill_count > 0;
                const char *hits = last ? hits_of(groove->fill, groove->fill_count, keys[d]) : hits_of(groove->rows, groove->row_count, keys[d]);
                for (size_t u = 0; hits != NULL && u < groove->units && count < 1000; u++) {
                    if (hits[u] == 'x') {
                        notes[count++] = plan_note(keys[d], position_add(bar_start, position_mul(unit, (long long)u)), unit);
                    }
                }
            }
            if (count == 0) {
                continue;
            }
            PlanLanePayload payload;
            memset(&payload, 0, sizeof(payload));
            payload.notes.notes = notes;
            payload.notes.note_count = count;
            LaneSpanId id;
            result = plan_add_lane_span(plan, section->node, PLAN_LANE_INNER_VOICE, LINES_VOICE_DRUMS + (int)d, section->span, &payload, &id);
            if (result == PLAN_OK) {
                result = plan_lane_span_set_state(plan, id, PLAN_STATE_REALIZED);
            }
            report->notes += count;
        }
        report->bars += (size_t)bars;
    }
    free(notes);
    for (size_t d = 0; result == PLAN_OK && d < drums; d++) {
        size_t at = table.count;
        for (size_t i = 0; i < table.count; i++) {
            if (table.lines[i].voice == LINES_VOICE_DRUMS + (int)d) {
                at = i; /* the voice has a row already (a range written over): replace it */
            }
        }
        if (at == table.count) {
            if (table.count == PLAN_LINES_MAX) {
                return PLAN_ERR_BAD_PAYLOAD;
            }
            table.count++;
        }
        PlanLine *line = &table.lines[at];
        line->voice = LINES_VOICE_DRUMS + (int)d;
        snprintf(line->role, sizeof(line->role), "drums");
        const PercussionKey *drum = percussion_map_key(keys[d]);
        snprintf(line->name, sizeof(line->name), "%s", drum != NULL && drum->drum != NULL ? drum->drum : "drum");
    }
    return result == PLAN_OK ? plan_set_lines(plan, &table) : result;
}
