#include "render/movement_build.h"

#include <stdbool.h>
#include <stdio.h>

#include <model/core/rational.h>
#include <realization/keyboard_fit.h>
#include <realization/movement.h>
#include <realization/performer_part.h>
#include <theory/knowledge/instrument.h>
#include <theory/knowledge/pattern_entry.h>

/*
 * The sustain pedal and the hands of the keyboard parts of a movement (R-832). The pedal markings are written from the chords of the
 * render; with the plan's keyboard `pattern` pedal only from the chords that start inside an accompaniment whose K11 pattern asks for
 * one (R-829). With hands `fit` each keyboard part is then fitted to two hands (R-831), under that pedal.
 */

static Rational earlier(Rational a, Rational b) {
    return rational_cmp(a, b) <= 0 ? a : b;
}

/* Whether the accompaniment's K11 pattern writes a pedal on each chord. */
static bool pattern_pedals(const KnowledgeSnapshot *knowledge, const RenderedAccompaniment *accompaniment) {
    const char *id = accompaniment->pattern == PLAN_ACCOMPANIMENT_ENTRY ? accompaniment->pattern_id
                                                                         : plan_accompaniment_entry_id(accompaniment->pattern);
    if (id == NULL || id[0] == '\0') {
        return false;
    }
    const PatternEntry *entry = knowledge_snapshot_pattern(knowledge, id);
    return entry != NULL && entry->kind == PATTERN_KIND_ACCOMPANIMENT && entry->accompaniment.pedal == PATTERN_PEDAL_CHORD;
}

/* The end a chord's marking is clipped to: the piece's end, and for the pattern pedal the end of the accompaniment the chord starts in.
   False when the chord has no marking (the pattern pedal and no accompaniment that asks for one holds the chord's start). */
static bool clip_end(const RenderedPlan *rendered, const KnowledgeSnapshot *knowledge, const TimeSpan *chord, Rational *end) {
    *end = earlier(chord->end.value, rendered->piece_end);
    if (rendered->keyboard.pedal == PLAN_KEYBOARD_PEDAL_CHORDS) {
        return true;
    }
    for (size_t i = 0; i < rendered->accompaniment_count; i++) {
        const RenderedAccompaniment *accompaniment = &rendered->accompaniments[i];
        if (rational_cmp(accompaniment->span.start.value, chord->start.value) <= 0 &&
            rational_cmp(chord->start.value, accompaniment->span.end.value) < 0 && pattern_pedals(knowledge, accompaniment)) {
            *end = earlier(*end, accompaniment->span.end.value);
            return true;
        }
    }
    return false;
}

static PlanExportResult write_pedal(PerformerPart *part, const RenderedPlan *rendered, const KnowledgeSnapshot *knowledge,
                                    PlanExportError *error) {
    Rational written = rational_ratio(0, 1);
    bool any = false;
    for (size_t i = 0; i < rendered->chord_count; i++) {
        const TimeSpan *chord = &rendered->chords[i];
        Rational end;
        if (!clip_end(rendered, knowledge, chord, &end) || rational_cmp(end, chord->start.value) <= 0 ||
            (any && rational_cmp(chord->start.value, written) < 0)) {
            continue;
        }
        PedalMarking marking = {PEDAL_SUSTAIN, {chord->start, musical_time_of(end)}};
        if (performer_part_add_pedal(part, &marking) != REALIZATION_OK) {
            render_set_message(error, "the pedal of part %s cannot be written", performer_part_id(part));
            return PLAN_EXPORT_ERR_NOT_REPRESENTABLE;
        }
        written = end;
        any = true;
    }
    return PLAN_EXPORT_OK;
}

PlanExportResult movement_keyboard(Movement *movement, const RenderedPlan *rendered, const KnowledgeSnapshot *knowledge,
                                   PlanExportError *error) {
    if (movement == NULL || rendered == NULL || knowledge == NULL) {
        return PLAN_EXPORT_ERR_NULL;
    }
    for (size_t p = 0; p < movement_part_count(movement); p++) {
        PerformerPart *part = movement_part_at(movement, p);
        const Instrument *instrument = knowledge_snapshot_instrument(knowledge, performer_part_instrument(part));
        if (instrument == NULL) {
            continue;
        }
        if (instrument->sustain_pedal && rendered->keyboard.pedal != PLAN_KEYBOARD_PEDAL_NONE) {
            PlanExportResult status = write_pedal(part, rendered, knowledge, error);
            if (status != PLAN_EXPORT_OK) {
                return status;
            }
        }
        if (rendered->keyboard.hands == PLAN_KEYBOARD_HANDS_FIT && instrument->has_keyboard) {
            RealizationResult fitted = keyboard_fit(movement, part, instrument, NULL);
            if (fitted == REALIZATION_ERR_ALLOC) {
                render_set_message(error, "out of memory");
                return PLAN_EXPORT_ERR_ALLOC;
            }
            if (fitted != REALIZATION_OK) {
                render_set_message(error, "the hands of part %s cannot be fitted", performer_part_id(part));
                return PLAN_EXPORT_ERR_NOT_REPRESENTABLE;
            }
        }
    }
    return PLAN_EXPORT_OK;
}
