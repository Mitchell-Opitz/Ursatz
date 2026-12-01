# Keyboard: hands and playability

The playability check of a performer part (P75, R-830) lives in `realization/playability.{h,c}`. It reports what a person could not play and never changes a note. The hand fit (R-831, `realization/keyboard_fit.{h,c}`) removes the faults it finds. [Back to the docs index](../README.md)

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

## The hand fit

The piano reduction gives a whole line one staff (the bass and the accompaniment to the left hand), so a bass and a chord or figure above it can reach two octaves in one hand. `keyboard_fit(movement, part, instrument, report)` changes the part so the check finds nothing. It does nothing for an instrument without keyboard fields, a part without two staves or a percussion part.

A note's line role is that of the line its first derivation source names; a note with no source counts as an accompaniment note. The fit goes onset by onset in time order. At an onset:

0. One key, one note. Notes struck together on one key keep the melody's, else the bass's, else the first; the rest leave the part. A struck note on a key an earlier note still sounds cuts that earlier note at the onset, unless the earlier note is the melody's: then the struck note leaves.
1. The notes are taken melody, bass, then the rest from the highest. A melody note is the right hand's and a bass note the left hand's. When one does not fit its hand with the notes of other lines the hand still holds, those notes are cut at its onset.
2. Any other note takes the first of: its staff, its staff after cutting the notes the hand holds there (never a melody note), the other staff, the other staff after cutting. A hand takes a note when its position with the note spans at most the hand span, holds at most the notes per hand, the pitch is in neither hand's position, and the left hand's highest note stays at or below the right hand's lowest. The position is the one of the check, so a sustain pedal marking frees a held note.
3. An accompaniment, chords or pad note that fits neither hand moves by -12, +12, -24 or +24: the first pitch in the instrument's range, above the lowest bass note and below the highest melody note sounding then, that its staff or else the other takes.
4. Else it leaves the part when its pitch class sounds then, and otherwise stays; the check reports it.

A cut ends the note at the onset. A move changes the note's `midi` and keeps its written name. A changed note keeps its id, its sources and its run, and its derivation operation becomes `keyboard`. A note that leaves is removed. The notes keep their order. The report counts `swapped` (took the other staff), `cut` (took a staff after cutting, and held notes cut for a melody or bass note), `moved`, `dropped` (left on a sounding pitch class), `unison` (cut or removed by rule 0) and `left` (stayed and still faulty).

Measured with the prototype (`phases/P75-measure` in Claude Master) on 141 cases and the 54 piece patterns, with and without a pedal at each chord: no stretch, crowd, crossing or shared key is left; the melody never changes; bass notes keep pitch and onset (one is removed on a key the melody holds). Per case at most 16.5 % of the notes change (12.5 % with the pedal), 10 % of the inner notes move an octave and 3.6 % leave. Cutting before swapping keeps a figure in its hand: swapping first made 557 swaps against 211 with the pedal.

The test `realization_keyboard_fit` pins the cut, the pedal that prevents it, the chord that swaps hands, the octave move, the one-key rule, the untouched cases and that a second fit changes nothing.
