#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <model/pitch/midi_pitch.h>
#include <plan/plan_constraint.h>
#include <plan/plan_edit.h>
#include <plan/plan_state.h>
#include <theory/knowledge/knowledge_snapshot.h>
#include <ursatz_composer/accompaniment.h>

#include "lines/lines_internal.h"
#include "util/position.h"

/*
 * The accompaniment layers (R-822). A theme's accompaniment is one span of voice 1 over each idea; the layers replace it in the output: its voices
 * 1 to 8 are cleared and each layer is written by the accompaniment stage itself (a target span of the layer's base voice with an accompaniment
 * constraint of the K11 entry, `accomp_write_layer`, up to 12 draws); the bass layer instead figures the bass lane.
 */

#define DRAWS 12
#define CHORDS_BASE LINES_VOICE_CHORDS
#define ARPEGGIO_BASE LINES_VOICE_ARPEGGIO
#define PAD_BASE LINES_VOICE_PAD
#define BASS_LIMIT 60

typedef struct {
    NodeId owner;
    PlanSpan range;
} AccompSpan;

static bool in_material(const Plan *plan, NodeId id) {
    for (; id != PLAN_NODE_NONE; id = plan_node_parent(plan, id)) {
        if (plan_node_kind(plan, id) == PLAN_NODE_SECTION && plan_section_has_role(plan, id, SECTION_ROLE_MATERIAL)) {
            return true;
        }
    }
    return false;
}

static bool has_accompaniment_constraint(const Plan *plan, LaneSpanId id) {
    for (size_t c = 0; c < plan_lane_span_constraint_count(plan, id); c++) {
        if (plan_lane_span_constraint_at(plan, id, c)->kind == PLAN_CONSTRAINT_ACCOMPANIMENT) {
            return true;
        }
    }
    return false;
}

static int base_of(PatternLayer layer) {
    return layer == PATTERN_LAYER_CHORDS ? CHORDS_BASE : layer == PATTERN_LAYER_ARPEGGIO ? ARPEGGIO_BASE : PAD_BASE;
}

static const char *role_of(PatternLayer layer) {
    return layer == PATTERN_LAYER_CHORDS ? "chords" : layer == PATTERN_LAYER_PAD ? "pad" : "accompaniment";
}

/* The smallest pitch above `bass` of pitch class `pc`. */
static int nearest_above(int bass, int pc) {
    int pitch = bass + 1;
    while (pitch_class_of_midi(pitch) != pc) {
        pitch++;
    }
    return pitch;
}

/* The steps a figure has for the meter: the row of its meter, else its default steps. */
static const PatternStep *steps_for(const PatternAccompaniment *figure, const LinesContext *context, size_t *count) {
    char meter[16];
    snprintf(meter, sizeof(meter), "%d/%d", context->beats_per_bar, context->beat_unit);
    for (size_t m = 0; m < figure->meter_count; m++) {
        if (strcmp(figure->meters[m].meter, meter) == 0 && figure->meters[m].step_count > 0) {
            *count = figure->meters[m].step_count;
            return figure->meters[m].steps;
        }
    }
    *count = figure->step_count;
    return figure->steps;
}

/* The pitch class index of a role in a chord's tones (root, third, fifth, seventh), -1 for a role the chord lacks or that is the bass itself. */
static int role_index(PatternRole role, size_t pc_count) {
    int index = role == PATTERN_ROLE_ROOT ? 0 : role == PATTERN_ROLE_THIRD ? 1 : role == PATTERN_ROLE_FIFTH ? 2 : role == PATTERN_ROLE_SEVENTH ? 3 : -1;
    return index >= 0 && (size_t)index < pc_count ? index : -1;
}

/* The pitch a bass step gives over the bass note `bass` (R-822): the bass note for `chord`, `bass`, `root` at octave 0 and a role the chord lacks; an
   octave up for bass_octave; else the chord member nearest above the bass note. A pitch above 60 (or above the bass note when that is higher), or not
   below the melody sounding then, is the bass note instead. */
static int figured_pitch(const PatternStep *step, int bass, const int *pcs, size_t pc_count, int melody) {
    int pitch = bass;
    if (step->kind == PATTERN_STEP_BASS_OCTAVE) {
        pitch = bass + 12;
    } else if (step->kind == PATTERN_STEP_ROLE || step->kind == PATTERN_STEP_MEMBER) {
        PatternRole role = step->kind == PATTERN_STEP_ROLE ? step->role : (PatternRole)(step->member % 4);
        int index = role_index(role, pc_count);
        for (size_t o = 0; index < 0 && role != PATTERN_ROLE_BASS && o < step->or_count; o++) {
            index = role_index(step->or[o], pc_count);
        }
        if (role == PATTERN_ROLE_BASS || (role == PATTERN_ROLE_ROOT && step->octave == 0) || index < 0) {
            pitch = bass;
        } else {
            pitch = nearest_above(bass, pcs[index]) + 12 * step->octave;
        }
    }
    int limit = bass > BASS_LIMIT ? bass : BASS_LIMIT;
    if (pitch > limit || (melody >= 0 && pitch >= melody)) {
        pitch = bass;
    }
    return pitch;
}

/* Figures the bass lane spans inside the accompaniment spans by the entry's steps; the notes of a span are replaced. */
static void figure_bass(Plan *plan, const LinesContext *context, const PatternEntry *entry, const AccompSpan *spans, size_t span_count,
                        size_t *written_spans) {
    size_t step_count = 0;
    const PatternStep *steps = steps_for(&entry->accompaniment, context, &step_count);
    if (steps == NULL || step_count == 0) {
        return;
    }
    Rational unit = entry->accompaniment.beat_grid ? context->beat : (Rational){1, 8};
    PlanSpan whole = plan_node_span(plan, plan_root(plan));
    size_t found = plan_lane_find(plan, PLAN_LANE_BASS, 0, whole, NULL, 0);
    LaneSpanId *ids = found > 0 ? (LaneSpanId *)malloc(found * sizeof(LaneSpanId)) : NULL;
    PlanNote *notes = (PlanNote *)malloc(256 * sizeof(PlanNote));
    if (ids == NULL || notes == NULL) {
        free(ids);
        free(notes);
        return;
    }
    plan_lane_find(plan, PLAN_LANE_BASS, 0, whole, ids, found);
    for (size_t b = 0; b < found; b++) {
        PlanSpan range = plan_lane_span_span(plan, ids[b]);
        Rational range_end = position_add(range.start, range.length);
        bool inside = false;
        for (size_t s = 0; s < span_count && !inside; s++) {
            inside = rational_cmp(spans[s].range.start, range.start) <= 0 &&
                     rational_cmp(range_end, position_add(spans[s].range.start, spans[s].range.length)) <= 0;
        }
        if (!inside || plan_lane_span_state(plan, ids[b]) == PLAN_STATE_GIVEN) {
            continue;
        }
        size_t count = 0;
        for (Rational at = range.start; rational_cmp(at, range_end) < 0 && count < 256; ) {
            Rational stop = position_add(at, unit);
            if (rational_cmp(stop, range_end) > 0) {
                stop = range_end;
            }
            int bass = -1, melody = -1;
            const int *pcs = NULL;
            size_t pc_count = lines_chord_at(context, at, &pcs);
            bool has_bass = lines_sounding(context->bass, context->bass_count, at, &bass);
            if (!has_bass && !lines_sounding(context->bass, context->bass_count, range.start, &bass)) {
                break; /* no bass note to figure from */
            }
            if (!lines_sounding(context->melody, context->melody_count, at, &melody)) {
                melody = -1;
            }
            long long index = position_floor_units(position_remainder(at, context->bar), unit);
            const PatternStep *step = &steps[(size_t)index % step_count];
            if (step->kind != PATTERN_STEP_REST && pc_count > 0) {
                notes[count++] = plan_note(figured_pitch(step, bass, pcs, pc_count, melody), position_sub(at, range.start), position_sub(stop, at));
            }
            at = stop;
        }
        if (count == 0) {
            continue;
        }
        PlanLanePayload payload;
        memset(&payload, 0, sizeof(payload));
        payload.notes.notes = notes;
        payload.notes.note_count = count;
        if (plan_lane_span_write(plan, ids[b], &payload) == PLAN_OK) {
            (*written_spans)++;
        }
    }
    free(ids);
    free(notes);
}

/* One row of the plan's lines table for each voice of a layer that was written, named by the entry ("<name>", then "<name> 2" and on). */
static PlanResult add_layer_rows(Plan *plan, PatternLayer layer, const PatternEntry *entry) {
    int base = base_of(layer);
    PlanSpan whole = plan_node_span(plan, plan_root(plan));
    PlanResult result = PLAN_OK;
    PlanLines table;
    memset(&table, 0, sizeof(table));
    if (plan_lines(plan) != NULL) {
        table = *plan_lines(plan);
    }
    size_t ordinal = 0;
    for (int voice = base; result == PLAN_OK && voice < base + 8; voice++) {
        if (plan_lane_find(plan, PLAN_LANE_INNER_VOICE, voice, whole, NULL, 0) == 0) {
            continue;
        }
        ordinal++;
        size_t at = table.count;
        for (size_t i = 0; i < table.count; i++) {
            if (table.lines[i].voice == voice) {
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
        line->voice = voice;
        snprintf(line->role, sizeof(line->role), "%s", role_of(layer));
        if (ordinal == 1) {
            snprintf(line->name, sizeof(line->name), "%.47s", entry->name);
        } else {
            snprintf(line->name, sizeof(line->name), "%.40s %zu", entry->name, ordinal);
        }
    }
    return plan_set_lines(plan, &table);
}

PlanResult layers_write(Plan *plan, const LinesContext *context, const ComposerChords *chords, const LinesLayer *layers, size_t layer_count,
                        FillRng *rng, LinesLayerReport *reports, Rational from, Rational to) {
    PlanSpan whole = plan_node_span(plan, plan_root(plan));
    size_t found = plan_lane_find(plan, PLAN_LANE_INNER_VOICE, CHORDS_BASE, whole, NULL, 0);
    LaneSpanId *ids = found > 0 ? (LaneSpanId *)malloc(found * sizeof(LaneSpanId)) : NULL;
    AccompSpan *spans = found > 0 ? (AccompSpan *)malloc(found * sizeof(AccompSpan)) : NULL;
    if (found > 0 && (ids == NULL || spans == NULL)) {
        free(ids);
        free(spans);
        return PLAN_ERR_ALLOC;
    }
    plan_lane_find(plan, PLAN_LANE_INNER_VOICE, CHORDS_BASE, whole, ids, found);
    size_t span_count = 0;
    for (size_t i = 0; i < found; i++) {
        NodeId owner = plan_lane_span_owner(plan, ids[i]);
        PlanSpan range = plan_lane_span_span(plan, ids[i]);
        bool in_range = rational_cmp(range.start, from) >= 0 && (to.num == 0 || rational_cmp(range.start, to) < 0);
        if (has_accompaniment_constraint(plan, ids[i]) && !in_material(plan, owner) && in_range) {
            spans[span_count++] = (AccompSpan){owner, range};
        }
    }
    free(ids);
    PlanResult result = PLAN_OK;
    /* The accompaniment of the theme goes: voices 1 to 8 over each span. */
    for (size_t s = 0; result == PLAN_OK && s < span_count; s++) {
        for (int voice = CHORDS_BASE; result == PLAN_OK && voice < CHORDS_BASE + 8; voice++) {
            LaneSpanId old[8];
            size_t n = plan_lane_find(plan, PLAN_LANE_INNER_VOICE, voice, spans[s].range, old, 8);
            for (size_t k = 0; result == PLAN_OK && k < n && k < 8; k++) {
                result = plan_lane_span_remove(plan, old[k]);
            }
        }
    }
    for (size_t l = 0; result == PLAN_OK && l < layer_count; l++) {
        const PatternEntry *entry = knowledge_snapshot_pattern(chords->knowledge, layers[l].id);
        memset(&reports[l], 0, sizeof(reports[l]));
        snprintf(reports[l].id, sizeof(reports[l].id), "%s", layers[l].id);
        reports[l].layer = layers[l].layer;
        if (entry == NULL) {
            result = PLAN_ERR_BAD_PAYLOAD;
            break;
        }
        if (layers[l].layer == PATTERN_LAYER_BASS) {
            figure_bass(plan, context, entry, spans, span_count, &reports[l].spans);
            continue;
        }
        const int base = base_of(layers[l].layer);
        const int low = layers[l].layer == PATTERN_LAYER_ARPEGGIO ? 43 : PLAN_ACCOMPANIMENT_DEFAULT_LOW;
        const int high = layers[l].layer == PATTERN_LAYER_ARPEGGIO ? 72 : PLAN_ACCOMPANIMENT_DEFAULT_HIGH;
        for (size_t s = 0; result == PLAN_OK && s < span_count; s++) {
            LaneSpanId target;
            PlanLanePayload payload;
            memset(&payload, 0, sizeof(payload));
            result = plan_add_lane_span(plan, spans[s].owner, PLAN_LANE_INNER_VOICE, base, spans[s].range, &payload, &target);
            if (result != PLAN_OK) {
                break;
            }
            PlanConstraint constraint;
            memset(&constraint, 0, sizeof(constraint));
            constraint.kind = PLAN_CONSTRAINT_ACCOMPANIMENT;
            constraint.params.accompaniment.pattern = PLAN_ACCOMPANIMENT_ENTRY;
            constraint.params.accompaniment.texture = -1;
            constraint.params.accompaniment.low = low;
            constraint.params.accompaniment.high = high;
            snprintf(constraint.params.accompaniment.pattern_id, sizeof(constraint.params.accompaniment.pattern_id), "%s", layers[l].id);
            result = plan_lane_span_add_constraint(plan, target, &constraint);
            if (result == PLAN_OK) {
                result = plan_lane_span_set_state(plan, target, PLAN_STATE_CONSTRAINED);
            }
            if (result != PLAN_OK) {
                break;
            }
            if (accomp_write_layer(plan, target, base, chords, NULL, rng, DRAWS)) {
                reports[l].spans++;
            } else {
                result = plan_lane_span_remove(plan, target); /* the layer rests in this span */
                reports[l].empty++;
            }
        }
        if (result == PLAN_OK) {
            result = add_layer_rows(plan, layers[l].layer, entry);
        }
    }
    free(spans);
    return result;
}
