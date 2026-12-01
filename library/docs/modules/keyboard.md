# Keyboard: hands and playability

The playability check of a performer part (P75, R-830) lives in `realization/playability.{h,c}`. It reports what a person could not play and never changes a note. The hand fit that removes the faults (R-831) is added to this doc by P75 B3. [Back to the docs index](../README.md)

## The hand

A keyboard instrument's K12 entry may carry a `keyboard` object (R-828; see [knowledge.md](knowledge.md)): `hand_span` (the widest span of one hand in semitones), `notes_per_hand` (the most notes one hand plays at once) and `hand_crossing` (whether one hand may cross the other). The piano has 12, 5 and true.

A part with two staves and an instrument with these fields is read as two hands: staff 1 is the right hand and staff 2 the left (target architecture 4.8). A part of one staff, or an instrument without the fields, has no hands, and only the range and shared-key rules apply.

## The position and the pedal

A hand's position at an onset where it strikes is the set of pitches of:

- the notes of its staff struck at that onset, and
- the notes of its staff struck earlier that still sound at that onset, less each one a sustain pedal marking of the part holds.

A marking holds a note when it starts at or after the note's onset, is down at the onset being read, and lasts to the note's end or past it. A held note does not count, because the pedal keeps it sounding and the finger is free.

## The five rules

Each rule is a K13 observation of scope `performer-part` in `knowledge/rule/ursatz.json` (source `ursatz`, R-830). An observation is reported and never scored; it does not change which theme a request chooses.

| Rule | K13 code | When | Fields of the finding |
|---|---|---|---|
| `PLAYABILITY_OUT_OF_RANGE` | `out_of_range` | a note outside the instrument's `lowest` to `highest`, for an instrument with a range | `midi` |
| `PLAYABILITY_HAND_STRETCH` | `hand_stretch` | a hand that strikes has a position wider than `hand_span` | `staff`, `value` (the span), `limit` |
| `PLAYABILITY_HAND_CROWD` | `hand_crowd` | a hand that strikes has more distinct pitches than `notes_per_hand` | `staff`, `count`, `limit` |
| `PLAYABILITY_HAND_CROSSING` | `hand_crossing` | at an onset, the instrument does not allow crossing and a note of the left position is above a note of the right | `staff` (2) |
| `PLAYABILITY_SHARED_KEY` | `shared_key` | two notes of the part sound on one key at an onset, struck or held; once per onset and key | `midi`, `staff` |

A percussion part has no findings.

## The check

```c
PlayabilityFinding found[64];
size_t count = 0;
RealizationResult status = playability_check(movement, part, instrument, found, 64, &count);
```

`count` is the number of findings there are and `found` holds the first 64, in time order, then in the order of the table, then right hand before left or low key before high. A finding has its `at`, its `bar` (from the movement's meter map; 1 for the first full measure; 4/4 from time 0 when the movement has no map) and its `beat` (from 1, in units of the time signature's bottom number: quarters in 4/4), with `staff`, `midi`, `value`, `limit` and `count` set as the table says and 0 otherwise. `playability_rule_code` gives the K13 code of a rule.

The test `realization_playability` pins each rule, the pedal, the order, the cap and the one-staff part.
