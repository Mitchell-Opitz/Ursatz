#include <stdlib.h>
#include <string.h>

#include <plan/plan_state.h>

#include "texture/texture_internal.h"

/*
 * The accompaniment of an accented section (R-798): one bar of eighths, a `chord` step on each accent's eighth and a `rest` elsewhere, as a
 * K11 accompaniment figure the pattern path writes as an entry's. The onsets are beats of the meter from the barline.
 */
bool accent_hits_figure(const PlanMeter *meter, const Rational *accents, size_t count, PatternAccompaniment *out) {
    if (!meter || !accents || !out || count == 0 || meter->beats_per_bar <= 0 || meter->beat_unit <= 0 || 8 % meter->beat_unit != 0) {
        return false;
    }
    long long eighths_per_beat = 8 / meter->beat_unit;
    long long steps = (long long)meter->beats_per_bar * eighths_per_beat;
    if (steps < 1 || steps > PATTERN_STEP_MAX) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->compound = true; /* the figure is made for this meter, so it fits it */
    out->layer = PATTERN_LAYER_CHORDS;
    out->step_count = (size_t)steps;
    for (long long s = 0; s < steps; s++) {
        out->steps[s].kind = PATTERN_STEP_REST;
    }
    for (size_t a = 0; a < count; a++) {
        Rational at;
        if (rational_mul_int(accents[a], eighths_per_beat, &at) != RATIONAL_OK || at.den != 1 || at.num < 0 || at.num >= steps) {
            return false;
        }
        out->steps[at.num].kind = PATTERN_STEP_CHORD;
    }
    return true;
}

/* The notes of a bass span with each note that sounds across an accent onset split there: the second piece a new note of the same pitch made from the first. */
static PlanResult split_span(Plan *plan, LaneSpanId id, const Rational *accents, size_t accent_count) {
    const PlanLanePayload *payload = plan_lane_span_payload(plan, id);
    PlanSpan span = plan_lane_span_span(plan, id);
    size_t count = payload->notes.note_count;
    PlanNote *notes = malloc((count * (accent_count + 1) + 1) * sizeof(PlanNote));
    size_t made = 0;
    bool changed = false;
    if (!notes) {
        return PLAN_ERR_ALLOC;
    }
    for (size_t n = 0; n < count; n++) {
        PlanNote piece = payload->notes.notes[n];
        Rational end;
        if (rational_add(piece.offset, piece.duration, &end) != RATIONAL_OK) {
            free(notes);
            return PLAN_ERR_BAD_PAYLOAD;
        }
        PlanNoteId source = piece.id;
        for (size_t a = 0; a < accent_count; a++) {
            Rational at;
            if (rational_sub(accents[a], span.start, &at) != RATIONAL_OK) {
                free(notes);
                return PLAN_ERR_BAD_PAYLOAD;
            }
            if (rational_cmp(at, piece.offset) <= 0 || rational_cmp(at, end) >= 0) {
                continue;
            }
            Rational first_length;
            if (rational_sub(at, piece.offset, &first_length) != RATIONAL_OK) {
                free(notes);
                return PLAN_ERR_BAD_PAYLOAD;
            }
            PlanNote head = piece;
            head.duration = first_length;
            notes[made++] = head;
            piece.offset = at;
            piece.duration = (Rational){0, 1};
            if (rational_sub(end, at, &piece.duration) != RATIONAL_OK) {
                free(notes);
                return PLAN_ERR_BAD_PAYLOAD;
            }
            piece.id = PLAN_NOTE_NONE;
            piece.source = source;
            piece.operation = PLAN_NOTE_FROM_COPY;
            changed = true;
        }
        notes[made++] = piece;
    }
    PlanResult result = PLAN_OK;
    if (changed) {
        PlanLanePayload rewritten = *payload;
        rewritten.notes.notes = notes;
        rewritten.notes.note_count = made;
        result = plan_lane_span_write(plan, id, &rewritten);
        /* A Given span (a section taken from the loop, already split there) stays as it is. */
        result = result == PLAN_ERR_GIVEN_LOCKED ? PLAN_OK : result;
    }
    free(notes);
    return result;
}

PlanResult accent_hits_split_bass(Plan *plan) {
    PlanResult result = PLAN_OK;
    for (NodeId node = 1; result == PLAN_OK && node <= plan_node_count(plan); node++) {
        if (!plan_has_node(plan, node) || plan_node_kind(plan, node) != PLAN_NODE_SECTION) {
            continue;
        }
        const SectionDescription *section = plan_node_section(plan, node);
        PlanSpan span = plan_node_span(plan, node);
        LaneSpanId meters[2];
        if (!section || section->accent_count == 0 || plan_lane_find(plan, PLAN_LANE_METER, 0, span, meters, 2) != 1) {
            continue;
        }
        const PlanMeter meter = plan_lane_span_payload(plan, meters[0])->meter;
        Rational meter_start = plan_lane_span_span(plan, meters[0]).start;
        Rational end;
        Rational beat = {1, meter.beat_unit};
        Rational bar;
        if (meter.beat_unit <= 0 || meter.beats_per_bar <= 0 || rational_mul_int(beat, meter.beats_per_bar, &bar) != RATIONAL_OK ||
            plan_span_end(span, &end) != PLAN_OK) {
            continue;
        }
        /* The accent onsets of every bar the section reaches, as plan times. */
        Rational *times = malloc(sizeof(Rational) * SECTION_ACCENTS_MAX * 1024);
        size_t time_count = 0;
        if (!times) {
            return PLAN_ERR_ALLOC;
        }
        Rational barline = meter_start;
        while (rational_cmp(barline, end) < 0 && time_count + section->accent_count <= SECTION_ACCENTS_MAX * 1024) {
            for (size_t a = 0; a < section->accent_count; a++) {
                Rational offset, at;
                if (rational_mul(section->accents[a], beat, &offset) == RATIONAL_OK && rational_add(barline, offset, &at) == RATIONAL_OK &&
                    rational_cmp(at, span.start) > 0 && rational_cmp(at, end) < 0) {
                    times[time_count++] = at;
                }
            }
            if (rational_add(barline, bar, &barline) != RATIONAL_OK) {
                break;
            }
        }
        LaneSpanId bass[256];
        size_t spans = plan_lane_find(plan, PLAN_LANE_BASS, 0, span, bass, 256);
        for (size_t i = 0; result == PLAN_OK && i < spans && i < 256; i++) {
            result = split_span(plan, bass[i], times, time_count);
        }
        free(times);
    }
    return result;
}
