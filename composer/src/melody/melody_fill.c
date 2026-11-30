#include <ursatz_composer/locks.h>
#include <ursatz_composer/melody_fill.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <plan/plan_state.h>

#include "melody/melody_internal.h"

#define DEFAULT_RANGE_LOW 60
#define DEFAULT_RANGE_HIGH 84
#define DEFAULT_START_CELL 0
#define DEFAULT_NCT_TYPES (MELODY_NCT_PASSING | MELODY_NCT_NEIGHBOR)
#define DEFAULT_DENSITY 0
#define DEFAULT_CLIMAX 667

#define DEFAULT_CLIMAX_RISE 4
#define DEFAULT_CLIMAX_SLACK 150
#define DEFAULT_ATTEMPTS 48 /* melodies tried per call */
#define DEFAULT_COLOR_NOTE 2 /* the chance of the mode's characteristic step on a strong anchor (R-732) */
#define DEFAULT_KEEP 6      /* melodies kept; ones that repeat an earlier one are dropped */

#define MELODY_FILL_PARAMS_INIT                                                                                      \
    {DEFAULT_RANGE_LOW,   DEFAULT_RANGE_HIGH, DEFAULT_START_CELL, DEFAULT_NCT_TYPES, DEFAULT_DENSITY,               \
     DEFAULT_CLIMAX,      false,              DEFAULT_CLIMAX_RISE, DEFAULT_CLIMAX_SLACK, {1, 3},                    \
     DEFAULT_ATTEMPTS,    DEFAULT_KEEP,       {1, 1, 1, 1, 1, 1, 1, 1, 1, 1},         0,                        0,                        0,                        0, 0, 0, 0, false, DEFAULT_COLOR_NOTE, NULL, 0}

static const char *const HARD_RULE_NAMES[MELODY_RULE_COUNT] = {
    "forbidden-leap",   "forbidden-outline",       "no-crossing",          "parallel-octaves",
    "parallel-fifths",  "dissonance-against-bass", "strong-beat-chord-tone"};

const char *melody_hard_rule_name(MelodyHardRule rule) {
    return (unsigned)rule < MELODY_RULE_COUNT ? HARD_RULE_NAMES[rule] : NULL;
}

bool melody_hard_rule_find(const char *name, MelodyHardRule *rule) {
    for (unsigned i = 0; name && i < MELODY_RULE_COUNT; i++) {
        if (strcmp(name, HARD_RULE_NAMES[i]) == 0) {
            *rule = (MelodyHardRule)i;
            return true;
        }
    }
    return false;
}

static const char *const SOFT_GROUP_NAMES[MELODY_GROUP_COUNT] = {
    "melodic", "against_bass", "tendency",     "climax",  "contour", "ending_reduction", "waves",
    "central_range", "monotony", "seam",       "closure", "leaps",   "register"};

const char *melody_soft_group_name(MelodySoftGroup group) {
    return (unsigned)group < MELODY_GROUP_COUNT ? SOFT_GROUP_NAMES[group] : NULL;
}

bool melody_soft_group_find(const char *name, MelodySoftGroup *group) {
    for (unsigned i = 0; name && i < MELODY_GROUP_COUNT; i++) {
        if (strcmp(name, SOFT_GROUP_NAMES[i]) == 0) {
            *group = (MelodySoftGroup)i;
            return true;
        }
    }
    return false;
}

MelodyFillParams melody_fill_params_default(void) {
    MelodyFillParams params = MELODY_FILL_PARAMS_INIT;
    return params;
}

static const MelodyFillParams *params_of(const void *params) {
    static const MelodyFillParams defaults = MELODY_FILL_PARAMS_INIT;
    return params ? params : &defaults;
}

static bool same_melody(const MelodyCandidate *a, const MelodyCandidate *b) {
    if (a->count != b->count || a->pickup_count != b->pickup_count) {
        return false;
    }
    for (size_t i = 0; i < a->pickup_count; i++) {
        if (a->pickup_notes[i].pitch != b->pickup_notes[i].pitch) {
            return false;
        }
    }
    for (size_t i = 0; i < a->count; i++) {
        if (a->notes[i].pitch != b->notes[i].pitch || rational_cmp(a->notes[i].onset, b->notes[i].onset) != 0 ||
            rational_cmp(a->notes[i].duration, b->notes[i].duration) != 0) {
            return false;
        }
    }
    return true;
}

/* The label says whether the motive is the original or a development, then the pitches. */
static void melody_label(const MelodyCandidate *melody, char *label, size_t size) {
    int used = snprintf(label, size, "%s", melody->context.motive_given ? "original" : "developed");
    for (size_t i = 0; used > 0 && (size_t)used + 1 < size && i < melody->count; i++) {
        int written = snprintf(label + used, size - (size_t)used, " %d", melody->notes[i].pitch);
        if (written < 0) {
            break;
        }
        used += written;
    }
}

static bool melody_applies(const Plan *plan, FillTarget target, void *context) {
    MelodyContext *read;
    bool applies;
    if (target.kind != FILL_TARGET_LANE_SPAN) {
        return false;
    }
    read = malloc(sizeof(*read));
    if (!read) {
        return false;
    }
    applies = melody_context_read(plan, (LaneSpanId)target.id, composer_context_chords(context), read);
    free(read);
    return applies;
}

static bool melody_generate(const Plan *plan, FillTarget target, FillRng *rng, void *context,
                            FillCandidateList *out) {
    const MelodyFillParams *params = params_of(composer_context_params(context));
    /* A section with settings of its own (R-801) is filled with them. */
    if (target.kind == FILL_TARGET_LANE_SPAN && params->section_count > 0) {
        NodeId section = plan_section_of(plan, plan_lane_span_owner(plan, (LaneSpanId)target.id));
        for (size_t i = 0; i < params->section_count; i++) {
            if (params->sections[i].section == section) {
                params = &params->sections[i].params;
                break;
            }
        }
    }
    MelodyContext *read = malloc(sizeof(*read));
    MelodyCandidate *kept[MELODY_KEEP_MAX];
    size_t keep = params->keep < MELODY_KEEP_MAX ? params->keep : MELODY_KEEP_MAX;
    size_t kept_count = 0;
    MelodyCandidate *scratch = malloc(sizeof(*scratch));
    bool ok = read && scratch;
    int shifts[5];
    size_t shift_count = 0;
    /* A span the operator does not read, or a motive that cannot be placed, leaves the span open. */
    if (ok && (target.kind != FILL_TARGET_LANE_SPAN || !melody_context_read(plan, (LaneSpanId)target.id, composer_context_chords(context), read))) {
        ok = false;
    }
    /* The bars right before the target that share one rhythm, for the rhythm repetition cap (R-479). */
    if (ok && params->rhythm_repeat_bars > 0 && !melody_context_read_repeats(plan, read)) {
        ok = false;
    }
    /* The octave of the motive's notes is chosen per attempt from the ranked shifts (R-334); one that fits none leaves the span open. */
    if (ok) {
        shift_count = melody_realize_shifts(read, params, shifts);
    }
    /* The strict round first; a motive that no strict attempt composes gets a relaxed round (R-338). */
    for (size_t round = 0; ok && shift_count > 0 && round < 2 && read->motive_count > 0; round++) {
        if (round == 1 && kept_count > 0) {
            break;
        }
        for (size_t attempt = 0; ok && attempt < params->attempts && kept_count < keep; attempt++) {
            bool repeat = false;
            PhraseVerdict verdict;
            /* The first half of the attempts keeps the figures the framework labels; the second moves every clash to a chord tone.
               A liquidated residue keeps its figures in the strict round, so its head interval is what sounds (R-345). */
            bool keep_figures = attempt < params->attempts / 2 || (read->liquidated && round == 0);
            if (!melody_build(read, params, shifts[attempt % shift_count], keep_figures, round == 1, rng, scratch)) {
                continue;
            }
            /* Only melodies that pass the hard rules are proposed; none passing leaves the span open. */
            if (!melody_judge(scratch, &verdict)) {
                ok = false;
                break;
            }
            if (verdict.hard) {
                continue;
            }
            for (size_t i = 0; i < kept_count; i++) {
                repeat = repeat || same_melody(kept[i], scratch);
            }
            if (repeat) {
                continue;
            }
            MelodyCandidate *payload = malloc(sizeof(*payload));
            char label[FILL_LABEL_MAX];
            if (!payload) {
                ok = false;
                break;
            }
            *payload = *scratch;
            melody_label(payload, label, sizeof(label));
            ok = fill_candidates_add(out, label, payload, free);
            kept[kept_count++] = payload;
        }
    }
    free(scratch);
    free(read);
    return ok;
}

/* A note that carries a note of the motive is made from it (R-601): its source is that note's plan id. A developed motive node's own
   notes, and a motive whose notes have no id, carry no link. */
static void link_to_motive(PlanNote *out, const MelodyNote *note, const MelodyContext *context) {
    if (note->motive_index >= 0 && (size_t)note->motive_index < MOTIVE_MAX_NOTES &&
        context->motive_note_id[note->motive_index] != PLAN_NOTE_NONE) {
        out->source = context->motive_note_id[note->motive_index];
        out->operation = PLAN_NOTE_FROM_MOTIVE;
    }
}

/* The target keeps its id and takes the notes, as one Realized span over the phrase. */
static PlanResult melody_apply(Plan *plan, FillTarget target, const FillCandidate *candidate, void *context) {
    const MelodyCandidate *melody = candidate ? candidate->payload : NULL;
    MelodyContext *read;
    PlanNote *notes;
    PlanLanePayload payload;
    PlanResult result = PLAN_OK;
    if (target.kind != FILL_TARGET_LANE_SPAN || !melody || melody->magic != MELODY_PAYLOAD_MAGIC ||
        melody->count == 0) {
        return PLAN_ERR_NULL;
    }
    read = malloc(sizeof(*read));
    notes = calloc(melody->count + melody->pickup_count, sizeof(*notes));
    if (!read || !notes) {
        free(read);
        free(notes);
        return PLAN_ERR_ALLOC;
    }
    /* The plan must still be what the melody was made for. */
    if (!melody_context_read(plan, (LaneSpanId)target.id, composer_context_chords(context), read) || read->count != melody->context.count ||
        rational_cmp(read->length, melody->context.length) != 0 ||
        rational_cmp(read->pickup, melody->context.pickup) != 0) {
        result = PLAN_ERR_BAD_PAYLOAD;
    }
    /* The span starts with the pickup: the notes are written from its start, the pickup's first. */
    for (size_t i = 0; result == PLAN_OK && i < melody->pickup_count + melody->count; i++) {
        const MelodyNote *note = i < melody->pickup_count ? &melody->pickup_notes[i]
                                                           : &melody->notes[i - melody->pickup_count];
        notes[i].midi = note->pitch;
        notes[i].spelled = false;
        notes[i].offset = position_add(note->onset, melody->context.pickup);
        notes[i].duration = note->duration;
        link_to_motive(&notes[i], note, &melody->context);
        if (position_is_far(notes[i].offset) || position_is_far(notes[i].duration)) {
            result = PLAN_ERR_BAD_TIME;
        }
    }
    if (result == PLAN_OK) {
        memset(&payload, 0, sizeof(payload));
        payload.notes.notes = notes;
        payload.notes.note_count = melody->pickup_count + melody->count;
        result = plan_lane_span_write(plan, (LaneSpanId)target.id, &payload);
    }
    free(read);
    free(notes);
    return result;
}

bool melody_candidate_realized(const FillCandidate *candidate, LaneSpanId *target, PlanNote *notes, size_t *count,
                               size_t capacity) {
    const MelodyCandidate *melody = candidate ? candidate->payload : NULL;
    size_t found = 0;
    if (!melody || !target || !notes || !count || melody->magic != MELODY_PAYLOAD_MAGIC) {
        return false;
    }
    for (size_t i = 0; i < melody->count; i++) {
        const MelodyNote *note = &melody->notes[i];
        if (note->motive_index < 0) {
            continue;
        }
        if (found >= capacity) {
            return false;
        }
        notes[found].midi = note->pitch;
        notes[found].spelled = false;
        notes[found].offset = position_add(note->onset, melody->context.pickup);
        notes[found].duration = note->duration;
        notes[found].id = PLAN_NOTE_NONE;
        notes[found].source = PLAN_NOTE_NONE;
        notes[found].operation = PLAN_NOTE_FROM_NONE;
        link_to_motive(&notes[found], note, &melody->context);
        found++;
    }
    if (found == 0) {
        return false;
    }
    *target = melody->context.target;
    *count = found;
    return true;
}

FillResult melody_fill_register(FillOperatorRegistry *registry, const MelodyFillParams *params, const ComposerChords *chords) {
    FillOperator operator_;
    memset(&operator_, 0, sizeof(operator_));
    operator_.generator.name = MELODY_FILL_OPERATOR_NAME;
    operator_.generator.supported_inputs = "Plan melody lane span over a written harmony and bass lane";
    operator_.generator.supported_outputs = "Plan melody lane span";
    operator_.generator.configuration_description = "melody range, motive start cell, non-chord tone types and density";
    operator_.generator.constraints_description = "chord tones on strong beats, NonChordTone figures, standard-counterpoint melodic and harmonic rules";
    operator_.generator.deterministic = true;
    operator_.generator.version = "1";
    operator_.kind = FILL_OPERATOR_FILL;
    operator_.applies = melody_applies;
    operator_.generate = melody_generate;
    operator_.apply = melody_apply;
    return composer_register_operator(registry, &operator_, params, chords);
}
