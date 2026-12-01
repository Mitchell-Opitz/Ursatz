#ifndef URSATZ_REALIZATION_PLAYABILITY_H
#define URSATZ_REALIZATION_PLAYABILITY_H

#include <stddef.h>

#include "model/core/rational.h"
#include "model/time/musical_time.h"
#include "realization/movement.h"
#include "realization/performer_part.h"
#include "realization/realization.h"
#include "theory/knowledge/instrument.h"

/*
 * The playability check of a performer part (R-830, target architecture 4.11): what a person could not play, reported and never
 * changed. The five rules are the K13 observations of knowledge/rule/ursatz.json; playability_rule_code gives each one's code.
 *
 * A note outside the instrument's range is `out_of_range`. For a part whose instrument has keyboard fields (K12 `keyboard`, R-828)
 * and two staves, a staff is a hand (1 right, 2 left). A hand's position at an onset where it strikes is the notes of its staff
 * struck there and the notes struck earlier that still sound there, less each one a sustain pedal marking of the part holds (the
 * marking starts at or after the note's onset, is down at the onset and lasts to the note's end): `hand_stretch` when the position
 * is wider than the hand span, `hand_crowd` when it holds more distinct pitches than the hand plays at once. At each onset of the
 * part, `hand_crossing` when the instrument does not allow crossing and a note of the left hand's position is above a note of the
 * right hand's, and `shared_key` for each pitch two notes of the part sound on at once. A percussion part has no findings.
 */

typedef enum {
    PLAYABILITY_OUT_OF_RANGE,
    PLAYABILITY_HAND_STRETCH,
    PLAYABILITY_HAND_CROWD,
    PLAYABILITY_HAND_CROSSING,
    PLAYABILITY_SHARED_KEY
} PlayabilityRule;

/* The K13 code of a rule: `out_of_range`, `hand_stretch`, `hand_crowd`, `hand_crossing` or `shared_key`; NULL for a value outside
   the enum. */
const char *playability_rule_code(PlayabilityRule rule);

/*
 * One finding. `at` is the onset; `bar` counts from the movement's first measure (1 without a pickup) and `beat` from 1 in the time
 * signature's unit (4/4: quarters), both from the movement's meter map, 4/4 from time 0 when it has none. `staff` is the hand of
 * hand_stretch and hand_crowd, 2 for hand_crossing (the hand that crosses), the staff of the first note sounding on the key for
 * shared_key and the note's own for out_of_range. `midi` is the note of out_of_range and shared_key (else 0). `value` is the span of
 * hand_stretch in semitones. `limit` is the hand span of hand_stretch or the notes per hand of hand_crowd. `count` is the distinct
 * pitches of hand_crowd. A field a rule does not use is 0.
 */
typedef struct {
    PlayabilityRule rule;
    MusicalTime at;
    int bar;
    Rational beat;
    int staff;
    int midi;
    int value;
    int limit;
    int count;
} PlayabilityFinding;

/*
 * Checks `part` of `movement` for an instrument. The findings come in time order, then rule order (the enum's), then hand (right
 * before left) or pitch (low before high). `*count` is the number of findings there are; `out` holds the first `max` of them (`out` may
 * be NULL when `max` is 0). REALIZATION_ERR_NULL for no movement, part, instrument or count; REALIZATION_ERR_BAD_VALUE when a time
 * does not fit the meter map's arithmetic; REALIZATION_ERR_ALLOC.
 */
RealizationResult playability_check(const Movement *movement, const PerformerPart *part, const Instrument *instrument,
                                    PlayabilityFinding *out, size_t max, size_t *count);

#endif
