#include <ursatz_composer/given.h>

#include <stdlib.h>
#include <string.h>

#include <theory/harmony/harmonic_function.h>
#include <theory/harmony/harmony_functions.h>

#include <ursatz_composer/harmony_phrase.h>
#include <plan/plan_state.h>

#include "util/position.h"
#include "harmony/harmony_internal.h"
#include "material/form_return_internal.h"
#include "util/util.h"
#include "structure/plan_util.h"

const char *given_result_name(GivenResult result) {
    switch (result) {
    case GIVEN_OK:
        return "ok";
    case GIVEN_ERR_NULL:
        return "null argument";
    case GIVEN_ERR_NOT_SECTION:
        return "not a theme section";
    case GIVEN_ERR_BAD_NOTES:
        return "notes that cannot be placed";
    case GIVEN_ERR_BAD_NUMERAL:
        return "numeral that cannot be read";
    case GIVEN_ERR_BAD_BAR:
        return "bar outside the section";
    case GIVEN_ERR_PAST_END:
        return "past the section's end";
    case GIVEN_ERR_KEY:
        return "not inside one key span";
    case GIVEN_ERR_METER:
        return "no supported meter";
    case GIVEN_ERR_OVERLAP:
        return "overlaps given material";
    case GIVEN_ERR_NOT_REALIZED:
        return "section not realized";
    case GIVEN_ERR_LENGTH:
        return "section of another length";
    case GIVEN_ERR_PLAN:
        return "refused by the plan";
    }
    return "unknown";
}

/* ------------------------------------------------------------- reading the plan */

/* The section, its meter, and where the material starts, read once for the three calls. */
typedef struct {
    PlanSpan section;
    PlanMeter meter;
    Rational bar_length;
    Rational start;     /* where the material starts */
} Placement;

static bool is_material(const Plan *plan, NodeId section) {
    return plan_section_has_role(plan, section, SECTION_ROLE_MATERIAL);
}

static GivenResult read_placement(const Plan *plan, NodeId section, size_t bar, Placement *out) {
    LaneSpanId meters[2];
    if (!plan || !out) {
        return GIVEN_ERR_NULL;
    }
    if (!plan_has_node(plan, section) || plan_node_kind(plan, section) != PLAN_NODE_SECTION ||
        is_material(plan, section)) {
        return GIVEN_ERR_NOT_SECTION;
    }
    out->section = plan_node_span(plan, section);
    if (plan_lane_find(plan, PLAN_LANE_METER, 0, out->section, meters, 2) != 1 ||
        !plan_span_contains(plan_lane_span_span(plan, meters[0]), out->section)) {
        return GIVEN_ERR_METER;
    }
    out->meter = plan_lane_span_payload(plan, meters[0])->meter;
    size_t cells;
    if (plan_meter_bar_length(&out->meter, &out->bar_length) != PLAN_OK ||
        !harmony_rhythm_cells_per_bar(&out->meter, &cells)) {
        return GIVEN_ERR_METER;
    }
    Rational end;
    if (rational_add(out->section.start, position_times(out->bar_length, bar), &out->start) != RATIONAL_OK ||
        plan_span_end(out->section, &end) != PLAN_OK) {
        return GIVEN_ERR_PLAN;
    }
    if (rational_cmp(out->start, end) >= 0) {
        return GIVEN_ERR_BAD_BAR;
    }
    return GIVEN_OK;
}

/* Whether span lies in the section, in one key span, and clear of every span of the lane and voice already there. */
static GivenResult check_room(const Plan *plan, const Placement *placement, PlanLaneKind lane, int voice,
                              PlanSpan span, SpelledKey *key) {
    LaneSpanId keys[2];
    if (!plan_span_contains(placement->section, span)) {
        return GIVEN_ERR_PAST_END;
    }
    if (plan_lane_find(plan, PLAN_LANE_REGION, 0, span, keys, 2) != 1 ||
        !plan_span_contains(plan_lane_span_span(plan, keys[0]), span)) {
        return GIVEN_ERR_KEY;
    }
    if (key) {
        *key = plan_lane_span_payload(plan, keys[0])->region;
    }
    if (plan_lane_find(plan, lane, voice, span, NULL, 0) != 0) {
        return GIVEN_ERR_OVERLAP;
    }
    return GIVEN_OK;
}

/* ------------------------------------------------------------- notes */

/*
 * The notes as a span from the start: the whole bars they fill, checked: in order, not overlapping, pitches in range.
 * A bass line has no rest: its notes tile the span.
 */
static GivenResult note_span(const Placement *placement, const PlanNote *notes, size_t count, bool tiled,
                             PlanSpan *out) {
    Rational end = {0, 1};
    if (!notes || count == 0) {
        return GIVEN_ERR_BAD_NOTES;
    }
    for (size_t i = 0; i < count; i++) {
        Rational note_end;
        if (notes[i].midi < 0 || notes[i].midi > 127 || notes[i].offset.num < 0 ||
            notes[i].duration.num <= 0 || notes[i].offset.den == 0 || notes[i].duration.den == 0 ||
            rational_cmp(notes[i].offset, end) < 0 || rational_add(notes[i].offset, notes[i].duration, &note_end) != RATIONAL_OK ||
            (tiled && rational_cmp(notes[i].offset, end) != 0)) {
            return GIVEN_ERR_BAD_NOTES;
        }
        end = note_end;
    }
    /* As many whole bars as the notes reach into. */
    size_t bars = 0;
    Rational length = {0, 1};
    while (rational_cmp(length, end) < 0) {
        if (bars > 4096 || rational_add(length, placement->bar_length, &length) != RATIONAL_OK) {
            return GIVEN_ERR_BAD_NOTES;
        }
        bars++;
    }
    if (tiled && rational_cmp(length, end) != 0) {
        return GIVEN_ERR_BAD_NOTES;
    }
    out->start = placement->start;
    out->length = length;
    return GIVEN_OK;
}

static GivenResult give_notes(Plan *plan, NodeId section, size_t bar, const PlanNote *notes, size_t count,
                              PlanLaneKind lane, int voice, bool tiled) {
    Placement placement;
    PlanSpan span;
    GivenResult result = read_placement(plan, section, bar, &placement);
    if (result == GIVEN_OK) {
        result = note_span(&placement, notes, count, tiled, &span);
    }
    if (result == GIVEN_OK) {
        result = check_room(plan, &placement, lane, voice, span, NULL);
    }
    if (result != GIVEN_OK) {
        return result;
    }
    PlanLanePayload payload;
    LaneSpanId id;
    memset(&payload, 0, sizeof(payload));
    payload.notes.notes = notes;
    payload.notes.note_count = count;
    if (plan_add_lane_span(plan, section, lane, voice, span, &payload, &id) != PLAN_OK ||
        plan_lane_span_set_state(plan, id, PLAN_STATE_GIVEN) != PLAN_OK) {
        return GIVEN_ERR_PLAN;
    }
    return GIVEN_OK;
}

GivenResult plan_give_melody(Plan *plan, NodeId section, size_t bar, const PlanNote *notes, size_t count) {
    return give_notes(plan, section, bar, notes, count, PLAN_LANE_MELODY, 0, false);
}

GivenResult plan_give_bass(Plan *plan, NodeId section, size_t bar, const PlanNote *notes, size_t count) {
    return give_notes(plan, section, bar, notes, count, PLAN_LANE_BASS, 0, true);
}

GivenResult plan_give_bass_with_rests(Plan *plan, NodeId section, size_t bar, const PlanNote *notes, size_t count) {
    return give_notes(plan, section, bar, notes, count, PLAN_LANE_BASS, 0, false);
}

GivenResult plan_give_inner_voice(Plan *plan, NodeId section, size_t bar, int voice, const PlanNote *notes, size_t count) {
    if (voice < 1 || voice > GIVEN_INNER_VOICES) {
        return GIVEN_ERR_BAD_NOTES;
    }
    return give_notes(plan, section, bar, notes, count, PLAN_LANE_INNER_VOICE, voice, false);
}

/* ------------------------------------------------------------- a progression */

/* The payload of a numeral in a mode: a diatonic chord with its function, else an applied chord. False when unreadable. */
static bool numeral_payload(const ComposerChords *chords, const SpelledKey *key, const char *numeral, PlanHarmony *out) {
    HarmonyKind kind = harmony_kind(chords, key);
    HarmonyMode mode = kind.mode;
    HarmonyChord chord;
    HarmonyAppliedChord applied;
    int inversion;
    memset(out, 0, sizeof(*out));
    if (!numeral || strlen(numeral) >= PLAN_ROMAN_NUMERAL_MAX) {
        return false;
    }
    strcpy(out->roman_numeral, numeral);
    if (harmony_roman_parse_in(&kind, numeral, &chord)) {
        HarmonyChord basic = chord;
        basic.borrowed_from = NULL;
        out->has_function = harmony_function_in(&kind, &basic, &out->function);
        out->borrowed_from = chord.borrowed_from;
        return true;
    }
    if (kind.modal == NULL && harmony_roman_parse_applied_inverted(mode, numeral, &applied, &inversion)) {
        out->function = HARMONIC_FUNCTION_DOMINANT;
        out->has_function = true;
        return true;
    }
    return false;
}

/* One Given harmony span with the payload of a numeral. */
static GivenResult add_given_harmony(Plan *plan, NodeId section, PlanSpan span, const PlanHarmony *harmony) {
    PlanLanePayload payload;
    LaneSpanId id;
    memset(&payload, 0, sizeof(payload));
    payload.harmony = *harmony;
    if (plan_add_lane_span(plan, section, PLAN_LANE_HARMONY, 0, span, &payload, &id) != PLAN_OK ||
        plan_lane_span_set_state(plan, id, PLAN_STATE_GIVEN) != PLAN_OK) {
        return GIVEN_ERR_PLAN;
    }
    return GIVEN_OK;
}

GivenResult plan_give_progression(Plan *plan, NodeId section, size_t bar, const char *const *numerals, size_t count,
                                  size_t cells_per_chord) {
    return plan_give_progression_in(plan, NULL, section, bar, numerals, count, cells_per_chord);
}

GivenResult plan_give_progression_in(Plan *plan, const ComposerChords *chords, NodeId section, size_t bar, const char *const *numerals,
                                     size_t count, size_t cells_per_chord) {
    Placement placement;
    size_t cells;
    GivenResult result = read_placement(plan, section, bar, &placement);
    if (result != GIVEN_OK) {
        return result;
    }
    if (!numerals || count == 0 || cells_per_chord == 0 || count > 4096 || cells_per_chord > 4096) {
        return GIVEN_ERR_BAD_NUMERAL;
    }
    Rational cell_length;
    if (!harmony_rhythm_cells_per_bar(&placement.meter, &cells) ||
        rational_div_int(placement.bar_length, cells, &cell_length) != RATIONAL_OK) {
        return GIVEN_ERR_METER;
    }
    PlanSpan whole = {placement.start, position_times(cell_length, count * cells_per_chord)};
    SpelledKey key;
    result = check_room(plan, &placement, PLAN_LANE_HARMONY, 0, whole, &key);
    if (result != GIVEN_OK) {
        return result;
    }
    PlanHarmony *payloads = calloc(count, sizeof(PlanHarmony));
    if (!payloads) {
        return GIVEN_ERR_PLAN;
    }
    for (size_t i = 0; i < count; i++) {
        if (!numeral_payload(chords, &key, numerals[i], &payloads[i])) {
            free(payloads);
            return GIVEN_ERR_BAD_NUMERAL;
        }
    }
    result = GIVEN_OK;
    for (size_t i = 0; result == GIVEN_OK && i < count; i++) {
        PlanSpan span = {{0, 1}, position_times(cell_length, cells_per_chord)};
        result = rational_add(placement.start, position_times(cell_length, i * cells_per_chord), &span.start) == RATIONAL_OK
                     ? add_given_harmony(plan, section, span, &payloads[i])
                     : GIVEN_ERR_PLAN;
    }
    free(payloads);
    return result;
}

GivenResult plan_give_chords(Plan *plan, NodeId section, const GivenChord *chords, size_t count) {
    return plan_give_chords_in(plan, NULL, section, chords, count);
}

GivenResult plan_give_chords_in(Plan *plan, const ComposerChords *tones, NodeId section, const GivenChord *chords, size_t count) {
    Placement placement;
    GivenResult result = read_placement(plan, section, 0, &placement);
    if (result != GIVEN_OK) {
        return result;
    }
    if (!chords || count == 0 || count > 4096) {
        return GIVEN_ERR_BAD_NUMERAL;
    }
    PlanHarmony *payloads = calloc(count, sizeof(PlanHarmony));
    PlanSpan *spans = calloc(count, sizeof(PlanSpan));
    if (!payloads || !spans) {
        free(payloads);
        free(spans);
        return GIVEN_ERR_PLAN;
    }
    for (size_t i = 0; result == GIVEN_OK && i < count; i++) {
        SpelledKey key;
        if (chords[i].onset.num < 0 || chords[i].onset.den <= 0 || chords[i].length.num <= 0 ||
            chords[i].length.den <= 0 ||
            rational_add(placement.section.start, chords[i].onset, &spans[i].start) != RATIONAL_OK) {
            result = GIVEN_ERR_BAD_NUMERAL;
            break;
        }
        spans[i].length = chords[i].length;
        result = check_room(plan, &placement, PLAN_LANE_HARMONY, 0, spans[i], &key);
        if (result == GIVEN_OK && !numeral_payload(tones, &key, chords[i].numeral, &payloads[i])) {
            result = GIVEN_ERR_BAD_NUMERAL;
        }
        for (size_t j = 0; result == GIVEN_OK && j < i; j++) {
            Rational end_i, end_j;
            if (plan_span_end(spans[i], &end_i) != PLAN_OK || plan_span_end(spans[j], &end_j) != PLAN_OK) {
                result = GIVEN_ERR_PLAN;
            } else if (rational_cmp(spans[i].start, end_j) < 0 && rational_cmp(spans[j].start, end_i) < 0) {
                result = GIVEN_ERR_OVERLAP;
            }
        }
    }
    for (size_t i = 0; result == GIVEN_OK && i < count; i++) {
        result = add_given_harmony(plan, section, spans[i], &payloads[i]);
    }
    free(payloads);
    free(spans);
    return result;
}

bool given_cell_length(const PlanMeter *meter, Rational *length) {
    size_t cells;
    Rational bar;
    return meter && length && harmony_rhythm_cells_per_bar(meter, &cells) &&
           rational_make(meter->beats_per_bar, (long long)meter->beat_unit * cells, &bar) == RATIONAL_OK &&
           ((*length = bar), true);
}

/* ------------------------------------------------------------- a section */

static void drop_motive_refs(PlanConstraint *constraints, size_t *count) {
    size_t kept = 0;
    for (size_t i = 0; i < *count; i++) {
        if (constraints[i].kind != PLAN_CONSTRAINT_MOTIVE_REF) {
            constraints[kept++] = constraints[i];
        }
    }
    *count = kept;
}

/* The pickup of a section: the length of its PICKUP constraint, else nothing. */
static Rational section_pickup(const Plan *plan, NodeId section) {
    for (size_t i = 0; i < plan_node_constraint_count(plan, section); i++) {
        const PlanConstraint *constraint = plan_node_constraint_at(plan, section, i);
        if (constraint->kind == PLAN_CONSTRAINT_PICKUP) {
            return constraint->params.pickup;
        }
    }
    return (Rational){0, 1};
}

/* Whether the copy's spans lie from the pickup before the section to its end, and hold pitches a note can have. */
static GivenResult copy_fits(const Plan *plan, NodeId section, const ReturnCopy *copy) {
    PlanSpan span = plan_node_span(plan, section);
    PlanSpan room = span;
    Rational pickup = section_pickup(plan, section);
    Rational before;
    if (rational_make(-pickup.num, pickup.den, &before) != RATIONAL_OK ||
        rational_add(span.start, before, &room.start) != RATIONAL_OK ||
        rational_add(span.length, pickup, &room.length) != RATIONAL_OK) {
        return GIVEN_ERR_LENGTH;
    }
    for (size_t i = 0; i < copy->span_count; i++) {
        const ReturnSpan *given = &copy->spans[i];
        if (!plan_span_contains(room, given->span)) {
            return GIVEN_ERR_LENGTH;
        }
        for (size_t n = 0; n < given->note_count; n++) {
            if (given->notes[n].midi < 0 || given->notes[n].midi > 127) {
                return GIVEN_ERR_BAD_NOTES;
            }
        }
        if (plan_lane_find(plan, given->lane, given->voice, given->span, NULL, 0) != 0) {
            return GIVEN_ERR_OVERLAP;
        }
    }
    return GIVEN_OK;
}

/* The pitch a note of a span takes in the arrangement: rests drop the span, an octave moves its notes by 12 semitones (R-845). */
static GivenResult arrange_copy(ReturnCopy *copy, const PlanPassArrangement *arrangement) {
    size_t kept = 0;
    for (size_t i = 0; i < copy->span_count; i++) {
        ReturnSpan *span = &copy->spans[i];
        bool rest = false;
        int octave = 0;
        if (span->lane == PLAN_LANE_MELODY) {
            rest = arrangement->melody_rest;
            octave = arrangement->melody_octave;
        } else if (span->lane == PLAN_LANE_BASS) {
            rest = arrangement->bass_rest;
            octave = arrangement->bass_octave;
        } else if (span->lane == PLAN_LANE_INNER_VOICE && span->voice >= 1 && span->voice <= 63) {
            uint64_t bit = (uint64_t)1 << span->voice;
            rest = (arrangement->rest & bit) != 0;
            octave = (arrangement->up & bit) != 0 ? 1 : (arrangement->down & bit) != 0 ? -1 : 0;
        }
        if (rest) {
            free(span->notes);
            free(span->constraints);
            continue;
        }
        for (size_t n = 0; octave != 0 && n < span->note_count; n++) {
            int moved = span->notes[n].midi + 12 * octave;
            if (moved < 0 || moved > 127) {
                return GIVEN_ERR_PLAN;
            }
            span->notes[n].midi = moved;
        }
        copy->spans[kept++] = *span;
    }
    copy->span_count = kept;
    return GIVEN_OK;
}

/*
 * plan_give_section, plan_graft_section and plan_give_section_arranged: the copy's spans take `state` (Given, or Realized for a graft);
 * with an arrangement the copy is filtered before it is written.
 */
static GivenResult give_section_as(Plan *plan, NodeId section, const Plan *source, NodeId source_section, PlanState state,
                                   const PlanPassArrangement *arrangement) {
    Placement placement;
    GivenResult result = read_placement(plan, section, 0, &placement);
    if (result != GIVEN_OK) {
        return result;
    }
    if (!source || !plan_has_node(source, source_section) || plan_node_kind(source, source_section) != PLAN_NODE_SECTION ||
        is_material(source, source_section)) {
        return source ? GIVEN_ERR_NOT_SECTION : GIVEN_ERR_NULL;
    }
    PlanSpan from = plan_node_span(source, source_section);
    PlanMeter meter;
    int shift;
    if (!return_source_ready(source, source_section)) {
        return GIVEN_ERR_NOT_REALIZED;
    }
    if (!return_meter_over(source, from, &meter) || meter.beats_per_bar != placement.meter.beats_per_bar ||
        meter.beat_unit != placement.meter.beat_unit) {
        return GIVEN_ERR_METER;
    }
    if (rational_cmp(from.length, placement.section.length) != 0) {
        return GIVEN_ERR_LENGTH;
    }
    if (plan_node_child_count(plan, section) != 0) {
        return GIVEN_ERR_OVERLAP;
    }
    if (!return_key_shift(source, from, plan, placement.section, &shift)) {
        return GIVEN_ERR_KEY;
    }
    ReturnCopy copy;
    if (!return_copy_read(source, source_section, &copy)) {
        return GIVEN_ERR_PLAN;
    }
    /* The spans belong to the section and are Given; the nodes keep the states they had. */
    for (size_t i = 0; i < copy.node_count; i++) {
        drop_motive_refs(copy.nodes[i].constraints, &copy.nodes[i].constraint_count);
    }
    for (size_t i = 0; i < copy.span_count; i++) {
        copy.spans[i].owner = RETURN_SECTION;
        copy.spans[i].state = state;
        drop_motive_refs(copy.spans[i].constraints, &copy.spans[i].constraint_count);
    }
    if (!return_copy_move(&copy, from.start, placement.section.start, shift)) {
        result = GIVEN_ERR_PLAN;
    } else {
        result = arrangement ? arrange_copy(&copy, arrangement) : GIVEN_OK;
        result = result == GIVEN_OK ? copy_fits(plan, section, &copy) : result;
    }
    if (result == GIVEN_OK && (return_copy_write(plan, section, &copy, PLAN_NOTE_FROM_NONE) != PLAN_OK ||
                               plan_node_set_state(plan, section, PLAN_STATE_REALIZED) != PLAN_OK)) {
        result = GIVEN_ERR_PLAN;
    }
    return_copy_destroy(&copy);
    return result;
}

GivenResult plan_give_section(Plan *plan, NodeId section, const Plan *source, NodeId source_section) {
    return give_section_as(plan, section, source, source_section, PLAN_STATE_GIVEN, NULL);
}

GivenResult plan_graft_section(Plan *plan, NodeId section, const Plan *source, NodeId source_section) {
    return give_section_as(plan, section, source, source_section, PLAN_STATE_REALIZED, NULL);
}

GivenResult plan_give_section_arranged(Plan *plan, NodeId section, const Plan *source, NodeId source_section,
                                       const PlanPassArrangement *arrangement) {
    return arrangement ? give_section_as(plan, section, source, source_section, PLAN_STATE_GIVEN, arrangement) : GIVEN_ERR_NULL;
}

/* ------------------------------------------------------------- the gaps */

#define MAX_GIVEN_SPANS 64

static PlanSpan between(Rational from, Rational to) {
    PlanSpan span = {from, {0, 1}};
    if (rational_sub(to, from, &span.length) != RATIONAL_OK) {
        span.length.num = 0;
        span.length.den = 1;
    }
    return span;
}

bool given_touches(const Plan *plan, PlanLaneKind lane, int voice, PlanSpan span) {
    LaneSpanId ids[MAX_GIVEN_SPANS];
    size_t found = plan_lane_find(plan, lane, voice, span, ids, MAX_GIVEN_SPANS);
    for (size_t i = 0; i < found && i < MAX_GIVEN_SPANS; i++) {
        if (plan_lane_span_state(plan, ids[i]) == PLAN_STATE_GIVEN) {
            return true;
        }
    }
    return false;
}

size_t given_gaps(const Plan *plan, PlanLaneKind lane, int voice, PlanSpan span, PlanSpan *out, size_t capacity) {
    LaneSpanId ids[MAX_GIVEN_SPANS];
    size_t found = plan_lane_find(plan, lane, voice, span, ids, MAX_GIVEN_SPANS);
    Rational end;
    Rational at = span.start;
    size_t count = 0;
    if (plan_span_end(span, &end) != PLAN_OK) {
        return 0;
    }
    if (found > MAX_GIVEN_SPANS) {
        found = MAX_GIVEN_SPANS;
    }
    for (size_t i = 0; i < found; i++) {
        if (plan_lane_span_state(plan, ids[i]) != PLAN_STATE_GIVEN) {
            continue;
        }
        PlanSpan given = plan_lane_span_span(plan, ids[i]);
        Rational given_end;
        if (plan_span_end(given, &given_end) != PLAN_OK) {
            continue;
        }
        if (rational_cmp(given.start, at) > 0) {
            if (out && count < capacity) {
                out[count] = between(at, given.start);
            }
            count++;
        }
        if (rational_cmp(given_end, at) > 0) {
            at = given_end;
        }
    }
    if (rational_cmp(at, end) < 0) {
        if (out && count < capacity) {
            out[count] = between(at, end);
        }
        count++;
    }
    return count;
}

/* ------------------------------------------------------------- the snapshot */

typedef struct {
    PlanLaneKind lane;
    int voice;
    NodeId owner;
    PlanSpan span;
    PlanHarmony harmony;
    PlanNote *notes;
    size_t note_count;
} SnapshotEntry;

struct GivenSnapshot {
    SnapshotEntry *entries;
    size_t count;
};

void given_snapshot_destroy(GivenSnapshot *snapshot) {
    if (!snapshot) {
        return;
    }
    for (size_t i = 0; i < snapshot->count; i++) {
        free(snapshot->entries[i].notes);
    }
    free(snapshot->entries);
    free(snapshot);
}

/* Whether a lane span is material the user placed: Given, in a lane the user fills, owned by a section. */
static bool placed(const Plan *plan, LaneSpanId id) {
    PlanLaneKind lane = plan_lane_span_lane(plan, id);
    return plan_has_lane_span(plan, id) && plan_lane_span_state(plan, id) == PLAN_STATE_GIVEN &&
           (lane == PLAN_LANE_HARMONY || lane == PLAN_LANE_BASS || lane == PLAN_LANE_MELODY ||
            lane == PLAN_LANE_INNER_VOICE) &&
           plan_node_kind(plan, plan_lane_span_owner(plan, id)) == PLAN_NODE_SECTION;
}

GivenSnapshot *given_snapshot(const Plan *plan) {
    GivenSnapshot *snapshot = calloc(1, sizeof(*snapshot));
    size_t found = 0;
    if (!snapshot || !plan) {
        free(snapshot);
        return NULL;
    }
    for (LaneSpanId id = 1; id <= plan_lane_span_count(plan); id++) {
        found += placed(plan, id);
    }
    snapshot->entries = found ? calloc(found, sizeof(SnapshotEntry)) : NULL;
    if (found && !snapshot->entries) {
        free(snapshot);
        return NULL;
    }
    for (LaneSpanId id = 1; id <= plan_lane_span_count(plan); id++) {
        if (!placed(plan, id)) {
            continue;
        }
        SnapshotEntry *entry = &snapshot->entries[snapshot->count++];
        entry->lane = plan_lane_span_lane(plan, id);
        entry->voice = plan_lane_span_voice(plan, id);
        entry->owner = plan_lane_span_owner(plan, id);
        entry->span = plan_lane_span_span(plan, id);
        const PlanLanePayload *payload = plan_lane_span_payload(plan, id);
        if (entry->lane == PLAN_LANE_HARMONY) {
            entry->harmony = payload->harmony;
        } else if (payload->notes.note_count > 0) {
            entry->notes = malloc(payload->notes.note_count * sizeof(PlanNote));
            if (!entry->notes) {
                given_snapshot_destroy(snapshot);
                return NULL;
            }
            memcpy(entry->notes, payload->notes.notes, payload->notes.note_count * sizeof(PlanNote));
            entry->note_count = payload->notes.note_count;
        }
    }
    return snapshot;
}

static bool same_time(Rational a, Rational b) {
    return rational_cmp(a, b) == 0;
}

/* Whether the plan has a Given span like the entry: same lane, voice, owner and span, and the same payload. */
static bool entry_unchanged(const SnapshotEntry *entry, const Plan *plan) {
    LaneSpanId ids[8];
    size_t found = plan_lane_find(plan, entry->lane, entry->voice, entry->span, ids, 8);
    for (size_t i = 0; i < found && i < 8; i++) {
        PlanSpan span = plan_lane_span_span(plan, ids[i]);
        const PlanLanePayload *payload = plan_lane_span_payload(plan, ids[i]);
        if (plan_lane_span_state(plan, ids[i]) != PLAN_STATE_GIVEN || plan_lane_span_owner(plan, ids[i]) != entry->owner ||
            !same_time(span.start, entry->span.start) || !same_time(span.length, entry->span.length)) {
            continue;
        }
        if (entry->lane == PLAN_LANE_HARMONY) {
            return strcmp(payload->harmony.roman_numeral, entry->harmony.roman_numeral) == 0 &&
                   payload->harmony.has_function == entry->harmony.has_function &&
                   (!payload->harmony.has_function || payload->harmony.function == entry->harmony.function);
        }
        if (payload->notes.note_count != entry->note_count) {
            return false;
        }
        for (size_t n = 0; n < entry->note_count; n++) {
            const PlanNote *was = &entry->notes[n];
            const PlanNote *now = &payload->notes.notes[n];
            if (was->midi != now->midi || !same_time(was->offset, now->offset) ||
                !same_time(was->duration, now->duration)) {
                return false;
            }
        }
        return true;
    }
    return false;
}

size_t given_snapshot_report(const GivenSnapshot *snapshot, const Plan *plan, GivenReport *out, size_t capacity) {
    size_t runs = 0;
    for (size_t i = 0; snapshot && plan && i < snapshot->count; i++) {
        const SnapshotEntry *entry = &snapshot->entries[i];
        bool unchanged = entry_unchanged(entry, plan);
        GivenReport *last = runs > 0 && runs <= capacity && out ? &out[runs - 1] : NULL;
        Rational last_end;
        if (last && last->lane == entry->lane && last->voice == entry->voice && last->owner == entry->owner &&
            plan_span_end(last->span, &last_end) == PLAN_OK && same_time(last_end, entry->span.start)) {
            Rational end;
            if (plan_span_end(entry->span, &end) == PLAN_OK) {
                last->span = between(last->span.start, end);
            }
            last->spans++;
            last->unchanged = last->unchanged && unchanged;
            continue;
        }
        if (out && runs < capacity) {
            out[runs].lane = entry->lane;
            out[runs].voice = entry->voice;
            out[runs].owner = entry->owner;
            out[runs].span = entry->span;
            out[runs].spans = 1;
            out[runs].unchanged = unchanged;
        }
        runs++;
    }
    return runs;
}
