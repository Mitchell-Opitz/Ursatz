#include "realization/keyboard_fit.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "realization/performer_part_internal.h"

/* The line roles the fit tells apart. */
enum { ROLE_MELODY, ROLE_BASS, ROLE_MOVABLE, ROLE_OTHER };

typedef struct {
    Rational on;
    Rational end;
    int midi;
    int staff;
    int role;
    bool dropped;
} FitNote;

typedef struct {
    FitNote *notes;
    size_t *active;    /* the notes placed so far that may still sound, in placement order */
    size_t live;
    int *pitches[2];   /* scratch: the pitches of each hand's position */
    size_t *owners[2]; /* scratch: the note of each pitch of the position */
    size_t *saved;     /* scratch for a trial cut */
    Rational *ends;
    const PedalMarking *pedal; /* the marking that is down at `at`, or NULL */
    Rational at;
    int span;
    int count;
    int lowest;
    int highest;
    KeyboardFitReport report;
} Fit;

typedef struct {
    const char *id;
    int role;
} RoleOf;

static int compare_role_of(const void *left, const void *right) {
    return strcmp(((const RoleOf *)left)->id, ((const RoleOf *)right)->id);
}

static int role_class(LineRole role) {
    switch (role) {
    case LINE_ROLE_MELODY:
        return ROLE_MELODY;
    case LINE_ROLE_BASS:
        return ROLE_BASS;
    case LINE_ROLE_ACCOMPANIMENT:
    case LINE_ROLE_CHORDS:
    case LINE_ROLE_PAD:
        return ROLE_MOVABLE;
    default:
        return ROLE_OTHER;
    }
}

/* The marking that is down at `at`, advancing `*cursor` past the markings that ended; NULL when none is down. */
static const PedalMarking *pedal_down(const PerformerPart *part, size_t *cursor, Rational at) {
    size_t total = performer_part_pedal_count(part);
    while (*cursor < total && rational_cmp(performer_part_pedal_at(part, *cursor)->span.end.value, at) <= 0) {
        (*cursor)++;
    }
    if (*cursor < total) {
        const PedalMarking *pedal = performer_part_pedal_at(part, *cursor);
        if (rational_cmp(pedal->span.start.value, at) <= 0) {
            return pedal;
        }
    }
    return NULL;
}

/* True when the note is struck at `at`, or earlier and still sounding there and not held by the pedal. */
static bool fingers(const Fit *fit, const FitNote *note) {
    if (note->dropped) {
        return false;
    }
    int order = rational_cmp(note->on, fit->at);
    if (order == 0) {
        return true;
    }
    if (order > 0 || rational_cmp(note->end, fit->at) <= 0) {
        return false;
    }
    const PedalMarking *pedal = fit->pedal;
    return !(pedal != NULL && rational_cmp(pedal->span.start.value, note->on) >= 0 && rational_cmp(pedal->span.end.value, note->end) >= 0);
}

/* The position of a hand: fills pitches[hand] and owners[hand], returns the number of notes. */
static size_t position(Fit *fit, int hand) {
    size_t size = 0;
    for (size_t i = 0; i < fit->live; i++) {
        const FitNote *note = &fit->notes[fit->active[i]];
        if (note->staff == hand && fingers(fit, note)) {
            fit->pitches[hand - 1][size] = note->midi;
            fit->owners[hand - 1][size] = fit->active[i];
            size++;
        }
    }
    return size;
}

static bool contains(const int *pitches, size_t size, int midi) {
    for (size_t i = 0; i < size; i++) {
        if (pitches[i] == midi) {
            return true;
        }
    }
    return false;
}

/* The distinct pitches of a position and one more (`extra` below 0: none). */
static int distinct_with(const int *pitches, size_t size, int extra) {
    int distinct = 0;
    for (size_t i = 0; i < size; i++) {
        bool seen = false;
        for (size_t k = 0; k < i; k++) {
            seen = seen || pitches[k] == pitches[i];
        }
        distinct += seen ? 0 : 1;
    }
    return distinct + (extra >= 0 && !contains(pitches, size, extra) ? 1 : 0);
}

static void bounds(const int *pitches, size_t size, int extra, int *low, int *high) {
    *low = *high = extra;
    for (size_t i = 0; i < size; i++) {
        *low = pitches[i] < *low ? pitches[i] : *low;
        *high = pitches[i] > *high ? pitches[i] : *high;
    }
}

/* Whether the hand takes the pitch: the span, the count, the key free in both hands and the left hand not above the right. */
static bool takes(Fit *fit, int hand, int pitch) {
    size_t own = position(fit, hand);
    size_t other = position(fit, 3 - hand);
    const int *mine = fit->pitches[hand - 1];
    const int *theirs = fit->pitches[2 - hand];
    if (contains(mine, own, pitch) || contains(theirs, other, pitch)) {
        return false;
    }
    int low;
    int high;
    bounds(mine, own, pitch, &low, &high);
    if (high - low > fit->span || distinct_with(mine, own, pitch) > fit->count) {
        return false;
    }
    if (other > 0) {
        int other_low;
        int other_high;
        bounds(theirs, other, theirs[0], &other_low, &other_high);
        if (hand == 2 && high > other_low) {
            return false;
        }
        if (hand == 1 && low < other_high) {
            return false;
        }
    }
    return true;
}

/* Cuts the notes of the hand that are held (struck earlier, not melody notes) at the onset; keeps the cut when the hand then takes the
   pitch, else puts the notes back. */
static bool takes_after_cut(Fit *fit, int hand, int pitch) {
    size_t own = position(fit, hand);
    size_t held = 0;
    for (size_t i = 0; i < own; i++) {
        FitNote *note = &fit->notes[fit->owners[hand - 1][i]];
        if (rational_cmp(note->on, fit->at) < 0 && note->role != ROLE_MELODY) {
            fit->saved[held] = fit->owners[hand - 1][i];
            fit->ends[held] = note->end;
            held++;
        }
    }
    if (held == 0) {
        return false;
    }
    for (size_t i = 0; i < held; i++) {
        fit->notes[fit->saved[i]].end = fit->at;
    }
    if (takes(fit, hand, pitch)) {
        return true;
    }
    for (size_t i = 0; i < held; i++) {
        fit->notes[fit->saved[i]].end = fit->ends[i];
    }
    return false;
}

/* True when a note that is struck at `at` or sounds there plays this pitch class. */
static bool pitch_class_sounds(const Fit *fit, int midi) {
    for (size_t i = 0; i < fit->live; i++) {
        const FitNote *note = &fit->notes[fit->active[i]];
        if (!note->dropped && rational_cmp(note->end, fit->at) > 0 && note->midi % 12 == midi % 12) {
            return true;
        }
    }
    return false;
}

/* Whether the pitch is above the lowest bass note sounding now (true when none sounds). */
static bool above_lowest_bass(const Fit *fit, int pitch) {
    bool any = false;
    int lowest = 0;
    for (size_t i = 0; i < fit->live; i++) {
        const FitNote *note = &fit->notes[fit->active[i]];
        if (!note->dropped && note->role == ROLE_BASS && rational_cmp(note->end, fit->at) > 0 && (!any || note->midi < lowest)) {
            lowest = note->midi;
            any = true;
        }
    }
    return !any || pitch > lowest;
}

/* Whether the pitch is below the highest melody note sounding now (true when none sounds). */
static bool below_highest_melody(const Fit *fit, int pitch) {
    bool any = false;
    int highest = 0;
    for (size_t i = 0; i < fit->live; i++) {
        const FitNote *note = &fit->notes[fit->active[i]];
        if (!note->dropped && note->role == ROLE_MELODY && rational_cmp(note->end, fit->at) > 0 && (!any || note->midi > highest)) {
            highest = note->midi;
            any = true;
        }
    }
    return !any || pitch < highest;
}

/* A melody or bass note takes its hand; the notes of other lines the hand holds are cut when the note does not fit with them. */
static void place_melody_or_bass(Fit *fit, FitNote *note) {
    int hand = note->role == ROLE_MELODY ? 1 : 2;
    size_t own = position(fit, hand);
    size_t held = 0;
    for (size_t i = 0; i < own; i++) {
        const FitNote *other = &fit->notes[fit->owners[hand - 1][i]];
        if (rational_cmp(other->on, fit->at) < 0 && other->role != ROLE_MELODY && other->role != ROLE_BASS) {
            fit->saved[held++] = fit->owners[hand - 1][i];
        }
    }
    int low;
    int high;
    bounds(fit->pitches[hand - 1], own, note->midi, &low, &high);
    if (held > 0 && (high - low > fit->span || distinct_with(fit->pitches[hand - 1], own, note->midi) > fit->count)) {
        for (size_t i = 0; i < held; i++) {
            fit->notes[fit->saved[i]].end = fit->at;
        }
        fit->report.cut += held;
    }
    note->staff = hand;
}

/* Any other note: its staff, its staff after a cut, the other staff, the other staff after a cut; then an octave move for a movable
   line; then it leaves when its pitch class sounds, else it stays. */
static void place_other(Fit *fit, FitNote *note) {
    int preferred = note->staff;
    int other = 3 - preferred;
    if (takes(fit, preferred, note->midi)) {
        return;
    }
    if (takes_after_cut(fit, preferred, note->midi)) {
        fit->report.cut++;
        return;
    }
    if (takes(fit, other, note->midi)) {
        note->staff = other;
        fit->report.swapped++;
        return;
    }
    if (takes_after_cut(fit, other, note->midi)) {
        note->staff = other;
        fit->report.cut++;
        return;
    }
    if (note->role == ROLE_MOVABLE) {
        static const int SHIFTS[] = {-12, 12, -24, 24};
        for (size_t s = 0; s < sizeof SHIFTS / sizeof SHIFTS[0]; s++) {
            int pitch = note->midi + SHIFTS[s];
            if (pitch < fit->lowest || pitch > fit->highest || !above_lowest_bass(fit, pitch) || !below_highest_melody(fit, pitch)) {
                continue;
            }
            for (int k = 0; k < 2; k++) {
                int hand = k == 0 ? preferred : other;
                if (takes(fit, hand, pitch)) {
                    note->midi = pitch;
                    note->staff = hand;
                    fit->report.moved++;
                    return;
                }
            }
        }
    }
    if (pitch_class_sounds(fit, note->midi)) {
        note->dropped = true;
        fit->report.dropped++;
        return;
    }
    fit->report.left++;
}

/* Rule 0: of the notes struck together on one key one stays; a struck note on a key an earlier note still sounds cuts it (the melody's
   note stays, and the struck note leaves). `group` holds the note indices in placement order. */
static void one_key_one_note(Fit *fit, size_t *group, size_t size) {
    for (size_t i = 0; i < size; i++) {
        for (size_t k = 0; k < i; k++) {
            if (!fit->notes[group[k]].dropped && fit->notes[group[k]].midi == fit->notes[group[i]].midi) {
                fit->notes[group[i]].dropped = true;
                fit->report.unison++;
                break;
            }
        }
    }
    for (size_t i = 0; i < size; i++) {
        FitNote *note = &fit->notes[group[i]];
        if (note->dropped) {
            continue;
        }
        for (size_t k = 0; k < fit->live && !note->dropped; k++) {
            FitNote *held = &fit->notes[fit->active[k]];
            if (held->dropped || held->midi != note->midi || rational_cmp(held->on, fit->at) >= 0 ||
                rational_cmp(held->end, fit->at) <= 0) {
                continue;
            }
            if (held->role == ROLE_MELODY && note->role != ROLE_MELODY) {
                note->dropped = true;
            } else {
                held->end = fit->at;
            }
            fit->report.unison++;
        }
    }
}

typedef struct {
    Rational on;
    int rank;
    int midi;
    size_t index;
} Slot;

static int compare_slots(const void *left, const void *right) {
    const Slot *a = left;
    const Slot *b = right;
    int order = rational_cmp(a->on, b->on);
    if (order != 0) {
        return order;
    }
    if (a->rank != b->rank) {
        return a->rank < b->rank ? -1 : 1;
    }
    if (a->midi != b->midi) {
        return a->midi > b->midi ? -1 : 1;
    }
    return (a->index > b->index) - (a->index < b->index);
}

/* The role of each note of the part: the line its first derivation source names. */
static RealizationResult roles_of(const Movement *movement, const PerformerPart *part, FitNote *notes) {
    size_t lines = movement_line_count(movement);
    size_t line_notes = 0;
    for (size_t i = 0; i < lines; i++) {
        line_notes += line_note_count(movement_line_at(movement, i));
    }
    RoleOf *table = malloc((line_notes > 0 ? line_notes : 1) * sizeof(RoleOf));
    if (table == NULL) {
        return REALIZATION_ERR_ALLOC;
    }
    size_t filled = 0;
    for (size_t i = 0; i < lines; i++) {
        const Line *line = movement_line_at(movement, i);
        int role = role_class(line_role(line));
        for (size_t k = 0; k < line_note_count(line); k++) {
            table[filled].id = line_note_at(line, k)->id;
            table[filled].role = role;
            filled++;
        }
    }
    qsort(table, filled, sizeof(RoleOf), compare_role_of);
    size_t total = performer_part_note_count(part);
    for (size_t i = 0; i < total; i++) {
        const PerformerNote *note = performer_part_note_at(part, i);
        notes[i].role = ROLE_MOVABLE;
        if (note->derivation.source_count > 0) {
            RoleOf key = {note->derivation.sources[0], 0};
            const RoleOf *found = bsearch(&key, table, filled, sizeof(RoleOf), compare_role_of);
            if (found != NULL) {
                notes[i].role = found->role;
            }
        }
    }
    free(table);
    return REALIZATION_OK;
}

/* Writes the fitted notes back in one step, in their order; a changed note takes the operation `keyboard`. */
static RealizationResult write_back(PerformerPart *part, const FitNote *notes) {
    size_t total = performer_part_note_count(part);
    size_t kept = 0;
    for (size_t i = 0; i < total; i++) {
        kept += notes[i].dropped ? 0 : 1;
    }
    PerformerNote *fresh = malloc((kept > 0 ? kept : 1) * sizeof(PerformerNote));
    if (fresh == NULL) {
        return REALIZATION_ERR_ALLOC;
    }
    size_t at = 0;
    for (size_t i = 0; i < total; i++) {
        if (notes[i].dropped) {
            continue;
        }
        PerformerNote note = *performer_part_note_at(part, i);
        Rational end;
        if (rational_add(note.onset.value, note.duration.value, &end) != RATIONAL_OK) {
            free(fresh);
            return REALIZATION_ERR_BAD_VALUE;
        }
        bool changed = note.midi != notes[i].midi || note.staff != notes[i].staff || !rational_equals(end, notes[i].end);
        if (changed) {
            Rational length;
            if (rational_sub(notes[i].end, note.onset.value, &length) != RATIONAL_OK || duration_of(length, &note.duration) != DURATION_OK ||
                note_derivation_set_operation(&note.derivation, "keyboard") != REALIZATION_OK) {
                free(fresh);
                return REALIZATION_ERR_BAD_VALUE;
            }
            note.midi = notes[i].midi;
            note.staff = notes[i].staff;
        }
        fresh[at++] = note;
    }
    free(part->notes);
    part->notes = fresh;
    part->note_count = kept;
    part->note_capacity = kept > 0 ? kept : 1;
    return REALIZATION_OK;
}

RealizationResult keyboard_fit(Movement *movement, PerformerPart *part, const Instrument *instrument, KeyboardFitReport *report) {
    if (movement == NULL || part == NULL || instrument == NULL) {
        return REALIZATION_ERR_NULL;
    }
    if (report != NULL) {
        memset(report, 0, sizeof(*report));
    }
    size_t total = performer_part_note_count(part);
    if (!instrument->has_keyboard || performer_part_staff_count(part) != 2 || performer_part_percussion(part) || total == 0) {
        return REALIZATION_OK;
    }
    Fit fit;
    memset(&fit, 0, sizeof(fit));
    fit.notes = calloc(total, sizeof(FitNote));
    fit.active = malloc(total * sizeof(size_t));
    fit.pitches[0] = malloc(total * sizeof(int));
    fit.pitches[1] = malloc(total * sizeof(int));
    fit.owners[0] = malloc(total * sizeof(size_t));
    fit.owners[1] = malloc(total * sizeof(size_t));
    fit.saved = malloc(total * sizeof(size_t));
    fit.ends = malloc(total * sizeof(Rational));
    size_t *group = malloc(total * sizeof(size_t));
    Slot *slots = malloc(total * sizeof(Slot));
    RealizationResult result = REALIZATION_OK;
    if (fit.notes == NULL || fit.active == NULL || fit.pitches[0] == NULL || fit.pitches[1] == NULL || fit.owners[0] == NULL ||
        fit.owners[1] == NULL || fit.saved == NULL || fit.ends == NULL || group == NULL || slots == NULL) {
        result = REALIZATION_ERR_ALLOC;
        goto done;
    }
    fit.span = instrument->hand_span;
    fit.count = instrument->notes_per_hand;
    fit.lowest = instrument->has_range ? instrument->lowest : 0;
    fit.highest = instrument->has_range ? instrument->highest : 127;
    result = roles_of(movement, part, fit.notes);
    if (result != REALIZATION_OK) {
        goto done;
    }
    for (size_t i = 0; i < total; i++) {
        const PerformerNote *note = performer_part_note_at(part, i);
        fit.notes[i].on = note->onset.value;
        fit.notes[i].midi = note->midi;
        fit.notes[i].staff = note->staff;
        if (rational_add(note->onset.value, note->duration.value, &fit.notes[i].end) != RATIONAL_OK) {
            result = REALIZATION_ERR_BAD_VALUE;
            goto done;
        }
        slots[i].on = note->onset.value;
        slots[i].rank = fit.notes[i].role == ROLE_MELODY ? 0 : fit.notes[i].role == ROLE_BASS ? 1 : 2;
        slots[i].midi = note->midi;
        slots[i].index = i;
    }
    qsort(slots, total, sizeof(Slot), compare_slots);

    size_t pedal_cursor = 0;
    for (size_t first = 0; first < total;) {
        fit.at = slots[first].on;
        size_t after = first;
        size_t size = 0;
        while (after < total && rational_cmp(slots[after].on, fit.at) == 0) {
            group[size++] = slots[after].index;
            after++;
        }
        size_t kept = 0;
        for (size_t i = 0; i < fit.live; i++) {
            const FitNote *note = &fit.notes[fit.active[i]];
            if (!note->dropped && rational_cmp(note->end, fit.at) > 0) {
                fit.active[kept++] = fit.active[i];
            }
        }
        fit.live = kept;
        fit.pedal = pedal_down(part, &pedal_cursor, fit.at);

        one_key_one_note(&fit, group, size);
        for (size_t i = 0; i < size; i++) {
            FitNote *note = &fit.notes[group[i]];
            if (note->dropped) {
                continue;
            }
            if (note->role == ROLE_MELODY || note->role == ROLE_BASS) {
                place_melody_or_bass(&fit, note);
            } else {
                place_other(&fit, note);
            }
            if (!note->dropped) {
                fit.active[fit.live++] = group[i];
            }
        }
        first = after;
    }
    result = write_back(part, fit.notes);
    if (result == REALIZATION_OK && report != NULL) {
        *report = fit.report;
    }
done:
    free(fit.notes);
    free(fit.active);
    free(fit.pitches[0]);
    free(fit.pitches[1]);
    free(fit.owners[0]);
    free(fit.owners[1]);
    free(fit.saved);
    free(fit.ends);
    free(group);
    free(slots);
    return result;
}
