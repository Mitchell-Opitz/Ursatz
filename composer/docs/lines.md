# The lines pass (API 4.15, R-818)

After a theme is composed, the lines pass can add lines of their own beside its melody, bass and accompaniment: inner voices of the plan, each a line with a role and a name. They are written on each made theme's plan after the composition, so the compose run and the critic hear the theme as it was composed, and the plan file, the MIDI file, the MusicXML and the realization all carry them. A request without `lines` composes and writes as it did.

## The member

`lines` is a member of the theme request: `null`, or an object of the lines to write. This page covers `harmony`; the counter-melody, the accompaniment layers and the drums are the next members. A member that is not one is refused at `/lines/<x>`: "lines takes harmony, counter_melody, layers and drums".

| Member | Meaning |
|---|---|
| `harmony` | `null`, or `{"side": "below" or "above" (default below), "prefer": "thirds" or "sixths" (default thirds), "break": [...]}`. `break` is at most 32 of `"cadence"` (the last bar of each phrase) and whole bar numbers from 1 |

## The voice blocks

The plan's inner voices are numbered by block: the accompaniment is voices 1 to 8, the arpeggio layer 11 to 18, the pad layer 21 to 28, the harmony line 31, the counter-melody 32 and the drums 41 and up. Each line written is a lane span of its voice over each melody span (the melody span's owner and span, Realized) and a row of the plan's `lines` table `{voice, role, name}`: the harmony line is `{31, "harmony-line", "harmony line"}`. An [arrangement](arrangement.md) gives the lines to parts by those roles.

## The harmony line (R-820)

For each melody note, outside the break bars, in time order: the diatonic third and sixth on the line's side that are in the key's material, in the register (below 48 to 79, above 55 to 88) and more than 2 semitones above the bass sounding then. Each has a cost: 0 for a chord tone, else 3 on a strong position (a bar's start, the middle of a 4/4 bar, the second pulse of a 6/8 bar) and 1 elsewhere; plus a quarter of the leap from the previous harmony note; plus 0.5 for the interval not preferred; plus 100 for parallel fifths or octaves with the bass. The cheapest is taken (ties: the preferred interval, then the pitch nearer the melody) unless its cost is 100 or more, or 3 or more on a strong position.

Otherwise, and in a break bar, the line holds its previous note when that is a chord tone on its side making a third, fifth or sixth with the melody above the bass; else it takes the chord tone on its side at least 3 semitones from the melody (unison, third, fifth or sixth) nearest the previous note; else it rests. In a break bar equal notes in a row join into one. The line copies the melody's rhythm, a note for a note.

## The report

The response has `lines`, one entry for each theme: `{"harmony": {"notes", "thirds", "sixths", "held", "chord", "rests"}}`, the melody notes and how many were answered by a third, a sixth, a held note, a chord tone, or not at all. On the knight theme at seed 1 with the defaults it is 46 notes, 22 thirds, 16 sixths and 8 rests.

## Example

```json
{"schema": "ursatz-theme-request", "schema_version": 2, "into": "sentence", "key": "C", "material": "major", "meter": "4/4",
 "bars": 8, "cadence": "PAC", "seed": 1, "motives": [{"id": "A", "form": "full", "degrees": "1:e 3:e 5:e 3:e 1:q 5:q"}],
 "slots": {"basic": "A"}, "lines": {"harmony": {"side": "below", "prefer": "thirds", "break": ["cadence"]}}}
```

## Measured

The prototype (`phases/P74-measure/lines_proto.py`, four theme cases at seeds 1 to 10): the share of melody notes answered by a third or sixth below was at least 0.57 and 0.76 to 0.89 on average for each case; above, at least 0.62 and 0.77 to 0.99; parallels with the bass 0. The sweep `test_lines_sweep` pins the floors.
