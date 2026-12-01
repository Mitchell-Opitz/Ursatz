#include "lines/lines_internal.h"

#include <stdlib.h>
#include <string.h>

#include <model/pitch/pitch_material.h>
#include <model/time/time_signature.h>
#include <plan/plan_common.h>
#include <plan/plan_constraint.h>
#include <theory/tonality/spelled_key.h>

#include "harmony/harmony_internal.h"
#include "texture/texture_internal.h"
#include "util/position.h"

/* True for a node that is, or sits under, a section marked as source material. */
static bool in_material(const Plan *plan, NodeId id) {
    for (; id != PLAN_NODE_NONE; id = plan_node_parent(plan, id)) {
        if (plan_node_kind(plan, id) == PLAN_NODE_SECTION && plan_section_has_role(plan, id, SECTION_ROLE_MATERIAL)) {
            return true;
        }
    }
    return false;
}

void lines_context_free(LinesContext *context) {
    if (context == NULL) {
        return;
    }
    free(context->melody);
    free(context->bass);
    free(context->chords);
    free(context->sections);
    free(context->melody_spans);
    memset(context, 0, sizeof(*context));
}

static bool grow(void **items, size_t *capacity, size_t count, size_t size) {
    if (count < *capacity) {
        return true;
    }
    size_t next = *capacity == 0 ? 16 : *capacity * 2;
    void *grown = realloc(*items, next * size);
    if (grown == NULL) {
        return false;
    }
    *items = grown;
    *capacity = next;
    return true;
}

static int compare_notes(const void *left, const void *right) {
    const LinesNote *a = (const LinesNote *)left;
    const LinesNote *b = (const LinesNote *)right;
    int order = rational_cmp(a->onset, b->onset);
    if (order != 0) {
        return order;
    }
    return a->midi < b->midi ? -1 : (a->midi > b->midi ? 1 : 0);
}

/* Appends the notes of the lane spans of `lane` that overlap the section (not material), recording the span of each melody note. */
static bool read_lane(const Plan *plan, PlanLaneKind lane, PlanSpan within, LinesNote **notes, size_t *count, size_t *capacity,
                      LinesMelodySpan **spans, size_t *span_count, size_t *span_capacity) {
    size_t found = plan_lane_find(plan, lane, 0, within, NULL, 0);
    LaneSpanId *ids = found > 0 ? (LaneSpanId *)malloc(found * sizeof(LaneSpanId)) : NULL;
    if (found > 0 && ids == NULL) {
        return false;
    }
    plan_lane_find(plan, lane, 0, within, ids, found);
    bool ok = true;
    for (size_t i = 0; ok && i < found; i++) {
        NodeId owner = plan_lane_span_owner(plan, ids[i]);
        const PlanNotes *payload = &plan_lane_span_payload(plan, ids[i])->notes;
        if (in_material(plan, owner) || payload->note_count == 0) {
            continue;
        }
        PlanSpan range = plan_lane_span_span(plan, ids[i]);
        size_t first = *count;
        for (size_t k = 0; ok && k < payload->note_count; k++) {
            const PlanNote *note = &payload->notes[k];
            ok = grow((void **)notes, capacity, *count, sizeof(LinesNote));
            if (ok) {
                (*notes)[(*count)++] = (LinesNote){position_add(range.start, note->offset), note->duration, note->midi, ids[i]};
            }
        }
        if (ok && spans != NULL) {
            ok = grow((void **)spans, span_capacity, *span_count, sizeof(LinesMelodySpan));
            if (ok) {
                (*spans)[(*span_count)++] = (LinesMelodySpan){ids[i], owner, range, first, *count - first};
            }
        }
    }
    free(ids);
    return ok;
}

/* The chords and the key of one section; false only on allocation failure (a section whose harmony cannot be read has no chords). */
static bool read_section(const Plan *plan, NodeId section, const ComposerChords *composer_chords, LinesContext *out, size_t *chord_capacity,
                         size_t *section_capacity) {
    PlanSpan span = plan_node_span(plan, section);
    LaneSpanId ids[HARMONY_MAX_CHORDS];
    size_t found = plan_lane_find(plan, PLAN_LANE_HARMONY, 0, span, ids, HARMONY_MAX_CHORDS);
    SpelledKey key;
    if (found == 0 || found > HARMONY_MAX_CHORDS || !harmony_find_key(plan, ids[0], plan_lane_span_owner(plan, ids[0]), span, &key) ||
        key.material == NULL) {
        return true;
    }
    LinesSection record;
    memset(&record, 0, sizeof(record));
    record.node = section;
    record.span = span;
    record.scale = pitch_material_mask(key.material, spelled_key_tonic_pitch_class(&key));
    for (size_t c = 0; c < plan_node_child_count(plan, section) && record.phrase_count < LINES_PHRASES_MAX; c++) {
        NodeId child = plan_node_child_at(plan, section, c);
        if (plan_node_kind(plan, child) == PLAN_NODE_PHRASE) {
            PlanSpan phrase = plan_node_span(plan, child);
            record.phrase_end[record.phrase_count++] = position_add(phrase.start, phrase.length);
        }
    }
    if (!grow((void **)&out->sections, section_capacity, out->section_count, sizeof(LinesSection))) {
        return false;
    }
    out->sections[out->section_count++] = record;

    /* The meter, once: the first section's. */
    PhraseMetre metre;
    if (!out->has_meter && harmony_read_metre(plan, span, &metre)) {
        TimeSignature *signature = NULL;
        Duration beat;
        if (plan_meter_signature(metre.meter, &signature)) {
            bool made = time_signature_beat_length(signature, &beat) == DURATION_OK;
            out->compound = time_signature_is_compound(signature);
            time_signature_destroy(signature);
            if (made) {
                out->bar = metre.bar_length;
                out->beat = beat.value;
                out->beats_per_bar = metre.meter.beats_per_bar;
                out->beat_unit = metre.meter.beat_unit;
                out->has_meter = true;
            }
        }
    }

    PhraseChord chords[HARMONY_MAX_CHORDS];
    size_t count = 0;
    HarmonyKind kind = harmony_kind(composer_chords, &key);
    PhraseMetre read_metre_of;
    if (!harmony_read_lane_for(plan, span, &kind, chords, &count, &read_metre_of) || count == 0 || count > HARMONY_MAX_CHORDS) {
        return true;
    }
    size_t cells = 0;
    for (size_t i = 0; i < count; i++) {
        Rational from, length;
        LinesChord chord;
        memset(&chord, 0, sizeof(chord));
        if (!harmony_cells_of_span(&read_metre_of, cells, chords[i].cells, &from, &length) || !position_is_positive(length) ||
            !accomp_chord_tones(composer_chords, &key, &chords[i], chord.pcs, &chord.pc_count)) {
            return true;
        }
        chord.start = position_add(span.start, from);
        chord.end = position_add(chord.start, length);
        cells += chords[i].cells;
        if (!grow((void **)&out->chords, chord_capacity, out->chord_count, sizeof(LinesChord))) {
            return false;
        }
        out->chords[out->chord_count++] = chord;
    }
    return true;
}

bool lines_read(const Plan *plan, const ComposerChords *composer_chords, LinesContext *out) {
    memset(out, 0, sizeof(*out));
    if (plan == NULL || composer_chords == NULL || plan_root(plan) == PLAN_NODE_NONE) {
        return false;
    }
    PlanSpan whole = plan_node_span(plan, plan_root(plan));
    size_t note_capacity = 0, bass_capacity = 0, chord_capacity = 0, section_capacity = 0, span_capacity = 0, span_count = 0;
    bool ok = true;
    for (NodeId id = 1; ok && id <= plan_node_count(plan); id++) {
        if (plan_has_node(plan, id) && plan_node_kind(plan, id) == PLAN_NODE_SECTION && !in_material(plan, id)) {
            ok = read_section(plan, id, composer_chords, out, &chord_capacity, &section_capacity);
        }
    }
    ok = ok && read_lane(plan, PLAN_LANE_MELODY, whole, &out->melody, &out->melody_count, &note_capacity, &out->melody_spans, &span_count,
                         &span_capacity);
    out->melody_span_count = span_count;
    size_t unused_spans = 0, unused_capacity = 0;
    ok = ok && read_lane(plan, PLAN_LANE_BASS, whole, &out->bass, &out->bass_count, &bass_capacity, NULL, &unused_spans, &unused_capacity);
    if (!ok || out->melody_count == 0 || out->section_count == 0 || !out->has_meter) {
        lines_context_free(out);
        return false;
    }
    qsort(out->bass, out->bass_count, sizeof(LinesNote), compare_notes);
    /* The melody notes of a span are in time order already; the spans are in lane order. */
    return true;
}

bool lines_sounding(const LinesNote *notes, size_t count, Rational at, int *midi) {
    for (size_t i = 0; i < count; i++) {
        if (rational_cmp(notes[i].onset, at) <= 0 && rational_cmp(at, position_add(notes[i].onset, notes[i].duration)) < 0) {
            *midi = notes[i].midi;
            return true;
        }
    }
    return false;
}

size_t lines_chord_at(const LinesContext *context, Rational at, const int **pcs) {
    for (size_t i = 0; i < context->chord_count; i++) {
        if (rational_cmp(context->chords[i].start, at) <= 0 && rational_cmp(at, context->chords[i].end) < 0) {
            *pcs = context->chords[i].pcs;
            return context->chords[i].pc_count;
        }
    }
    *pcs = NULL;
    return 0;
}

unsigned lines_scale_at(const LinesContext *context, Rational at) {
    for (size_t i = 0; i < context->section_count; i++) {
        Rational end = position_add(context->sections[i].span.start, context->sections[i].span.length);
        if (rational_cmp(context->sections[i].span.start, at) <= 0 && rational_cmp(at, end) < 0) {
            return context->sections[i].scale;
        }
    }
    return 0;
}

bool lines_strong(const LinesContext *context, Rational at) {
    Rational position = position_remainder(at, context->bar);
    if (position.num == 0) {
        return true;
    }
    if (context->compound && context->beats_per_bar == 6) {
        return rational_cmp(position, context->beat) == 0; /* the second dotted-quarter pulse of a 6/8 bar */
    }
    return context->beats_per_bar == 4 && context->beat_unit == 4 && rational_cmp(position, (Rational){1, 2}) == 0;
}
