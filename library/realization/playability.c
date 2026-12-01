#include "realization/playability.h"

#include <stdbool.h>
#include <stdlib.h>

#include "model/time/meter_map.h"
#include "model/time/time_signature.h"

/* A note of the part as the check reads it: its sounding span, its key and its hand. */
typedef struct {
    Rational on;
    Rational end;
    int midi;
    int staff;
    size_t order; /* the note's place in the part, to keep a stable order among notes of one onset */
} Entry;

typedef struct {
    const MeterMap *meters;
    PlayabilityFinding *out;
    size_t max;
    size_t count;
    bool failed;
} Sink;

const char *playability_rule_code(PlayabilityRule rule) {
    switch (rule) {
    case PLAYABILITY_OUT_OF_RANGE:
        return "out_of_range";
    case PLAYABILITY_HAND_STRETCH:
        return "hand_stretch";
    case PLAYABILITY_HAND_CROWD:
        return "hand_crowd";
    case PLAYABILITY_HAND_CROSSING:
        return "hand_crossing";
    case PLAYABILITY_SHARED_KEY:
        return "shared_key";
    }
    return NULL;
}

/* The bar and the beat of a time: from the meter map, or 4/4 from time 0 when the movement has none. */
static bool locate(const MeterMap *meters, Rational at, int *bar, Rational *beat) {
    Rational start;
    Rational unit;
    if (meters == NULL) {
        long long whole;
        if (rational_floor(at, &whole) != RATIONAL_OK || whole >= 0x7fffffffLL || whole < 0) {
            return false;
        }
        *bar = (int)whole + 1;
        start = rational_ratio(whole, 1);
        unit = rational_ratio(1, 4);
    } else {
        MusicalTime time = musical_time_of(at);
        int index = 0;
        TimeSpan span;
        const MeterMapRegion *region = NULL;
        Duration length;
        if (meter_map_measure_index_at(meters, &time, &index) != METER_MAP_OK ||
            meter_map_measure_span(meters, index, &span) != METER_MAP_OK ||
            meter_map_region_of_measure(meters, index, &region) != METER_MAP_OK ||
            time_signature_unit_duration(meter_map_region_time_signature(region), &length) != DURATION_OK) {
            return false;
        }
        *bar = index;
        start = span.start.value;
        unit = length.value;
    }
    Rational into;
    Rational beats;
    return rational_sub(at, start, &into) == RATIONAL_OK && rational_div(into, unit, &beats) == RATIONAL_OK &&
           rational_add(beats, rational_ratio(1, 1), beat) == RATIONAL_OK;
}

static void emit(Sink *sink, PlayabilityRule rule, Rational at, int staff, int midi, int value, int limit, int count) {
    if (sink->count < sink->max) {
        PlayabilityFinding *finding = &sink->out[sink->count];
        finding->rule = rule;
        finding->at = musical_time_of(at);
        finding->staff = staff;
        finding->midi = midi;
        finding->value = value;
        finding->limit = limit;
        finding->count = count;
        if (!locate(sink->meters, at, &finding->bar, &finding->beat)) {
            sink->failed = true;
        }
    }
    sink->count++;
}

static int compare_entries(const void *left, const void *right) {
    const Entry *a = left;
    const Entry *b = right;
    int order = rational_cmp(a->on, b->on);
    return order != 0 ? order : (a->order > b->order) - (a->order < b->order);
}

/* The marking that is down at `at`, advancing `*cursor` past the markings that ended; NULL when none is down. Markings are in start
   order and do not overlap, so one is down at most. */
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

/* True when the pedal holds the note at its onset `at`: it starts at or after the note's onset and lasts to the note's end. */
static bool pedal_holds(const PedalMarking *pedal, const Entry *note) {
    return pedal != NULL && rational_cmp(pedal->span.start.value, note->on) >= 0 && rational_cmp(pedal->span.end.value, note->end) >= 0;
}

/* Adds the distinct pitch to a position, returns the new size. */
static size_t add_pitch(int *pitches, size_t size, int midi) {
    for (size_t i = 0; i < size; i++) {
        if (pitches[i] == midi) {
            return size;
        }
    }
    pitches[size] = midi;
    return size + 1;
}

static void span_of(const int *pitches, size_t size, int *lowest, int *highest) {
    *lowest = *highest = pitches[0];
    for (size_t i = 1; i < size; i++) {
        if (pitches[i] < *lowest) {
            *lowest = pitches[i];
        }
        if (pitches[i] > *highest) {
            *highest = pitches[i];
        }
    }
}

RealizationResult playability_check(const Movement *movement, const PerformerPart *part, const Instrument *instrument,
                                    PlayabilityFinding *out, size_t max, size_t *count) {
    if (movement == NULL || part == NULL || instrument == NULL || count == NULL || (out == NULL && max > 0)) {
        return REALIZATION_ERR_NULL;
    }
    *count = 0;
    size_t total = performer_part_note_count(part);
    if (total == 0 || performer_part_percussion(part) || instrument->percussion) {
        return REALIZATION_OK;
    }
    Entry *entries = malloc(total * sizeof(Entry));
    size_t *active = malloc(total * sizeof(size_t));
    int *position[2] = {malloc(total * sizeof(int)), malloc(total * sizeof(int))};
    int *sounding = malloc(total * sizeof(int));
    RealizationResult result = REALIZATION_OK;
    if (entries == NULL || active == NULL || position[0] == NULL || position[1] == NULL || sounding == NULL) {
        result = REALIZATION_ERR_ALLOC;
        goto done;
    }
    for (size_t i = 0; i < total; i++) {
        const PerformerNote *note = performer_part_note_at(part, i);
        entries[i].on = note->onset.value;
        entries[i].midi = note->midi;
        entries[i].staff = note->staff;
        entries[i].order = i;
        if (rational_add(note->onset.value, note->duration.value, &entries[i].end) != RATIONAL_OK) {
            result = REALIZATION_ERR_BAD_VALUE;
            goto done;
        }
    }
    qsort(entries, total, sizeof(Entry), compare_entries);

    const bool hands = instrument->has_keyboard && performer_part_staff_count(part) == 2;
    Sink sink = {movement_meter_map(movement), out, max, 0, false};
    size_t live = 0;
    size_t pedal_cursor = 0;
    for (size_t first = 0; first < total;) {
        const Rational at = entries[first].on;
        size_t after = first;
        while (after < total && rational_cmp(entries[after].on, at) == 0) {
            after++;
        }
        size_t kept = 0;
        for (size_t i = 0; i < live; i++) {
            if (rational_cmp(entries[active[i]].end, at) > 0) {
                active[kept++] = active[i];
            }
        }
        live = kept;
        for (size_t i = first; i < after; i++) {
            active[live++] = i;
        }

        if (instrument->has_range) {
            for (size_t i = first; i < after; i++) {
                if (entries[i].midi < instrument->lowest || entries[i].midi > instrument->highest) {
                    emit(&sink, PLAYABILITY_OUT_OF_RANGE, at, entries[i].staff, entries[i].midi, 0, 0, 0);
                }
            }
        }

        if (hands) {
            const PedalMarking *pedal = pedal_down(part, &pedal_cursor, at);
            size_t size[2] = {0, 0};
            bool struck[2] = {false, false};
            for (size_t i = 0; i < live; i++) {
                const Entry *note = &entries[active[i]];
                int hand = note->staff - 1;
                if (hand < 0 || hand > 1) {
                    continue;
                }
                bool is_struck = active[i] >= first && active[i] < after;
                if (is_struck) {
                    struck[hand] = true;
                } else if (pedal_holds(pedal, note)) {
                    continue;
                }
                size[hand] = add_pitch(position[hand], size[hand], note->midi);
            }
            for (int hand = 0; hand < 2; hand++) {
                int lowest;
                int highest;
                if (struck[hand] && size[hand] > 0) {
                    span_of(position[hand], size[hand], &lowest, &highest);
                    if (highest - lowest > instrument->hand_span) {
                        emit(&sink, PLAYABILITY_HAND_STRETCH, at, hand + 1, 0, highest - lowest, instrument->hand_span, 0);
                    }
                }
            }
            for (int hand = 0; hand < 2; hand++) {
                if (struck[hand] && size[hand] > (size_t)instrument->notes_per_hand) {
                    emit(&sink, PLAYABILITY_HAND_CROWD, at, hand + 1, 0, 0, instrument->notes_per_hand, (int)size[hand]);
                }
            }
            if (!instrument->hand_crossing && size[0] > 0 && size[1] > 0) {
                int right_low;
                int right_high;
                int left_low;
                int left_high;
                span_of(position[0], size[0], &right_low, &right_high);
                span_of(position[1], size[1], &left_low, &left_high);
                if (left_high > right_low) {
                    emit(&sink, PLAYABILITY_HAND_CROSSING, at, 2, 0, 0, 0, 0);
                }
            }
        }

        /* shared keys: a pitch two notes sound on, lowest pitch first */
        size_t sounds = 0;
        for (size_t i = 0; i < live; i++) {
            int midi = entries[active[i]].midi;
            size_t at_index = sounds++;
            while (at_index > 0 && sounding[at_index - 1] > midi) {
                sounding[at_index] = sounding[at_index - 1];
                at_index--;
            }
            sounding[at_index] = midi;
        }
        for (size_t i = 1; i < sounds; i++) {
            if (sounding[i] == sounding[i - 1] && (i == 1 || sounding[i - 2] != sounding[i])) {
                int staff = 1;
                for (size_t k = 0; k < live; k++) {
                    if (entries[active[k]].midi == sounding[i]) {
                        staff = entries[active[k]].staff;
                        break;
                    }
                }
                emit(&sink, PLAYABILITY_SHARED_KEY, at, staff, sounding[i], 0, 0, 0);
            }
        }
        first = after;
    }
    *count = sink.count;
    if (sink.failed) {
        result = REALIZATION_ERR_BAD_VALUE;
    }
done:
    free(entries);
    free(active);
    free(position[0]);
    free(position[1]);
    free(sounding);
    return result;
}
