# The arrangement (API 4.15, R-819)

Which performer parts play the lines of the music. Without an arrangement every output is as it was: one piano part holding every line. With one, the plan carries a `scoring`, and the plan file, the MIDI file and the MusicXML are written part by part: a track and a `<part>` for each, with its instrument's General MIDI program, on its own channel (a drum kit on channel 10).

## The member

`arrangement` is a member of the theme request, of the piece request (read like `accompaniment`, so the refusals are at `<base>/arrangement/...`) and of the export request. It is `null`, or an object with exactly one of:

| Member | Meaning |
|---|---|
| `ensemble` | a K12 ensemble id (`general-midi.instrument.horn-band`, `omt.instrument.solo-piano`): its slots are the parts. A slot's part id is its name lowercased (`Trumpets` is `trumpets`); the roles the slot lists (`roles`) are the lines it plays |
| `parts` | 1 to 16 of `{"id", "instrument", "name"?, "lines"}`: the id `^[a-z][a-z0-9-]*$` and distinct, the instrument a K12 instrument id, a name (the instrument's when left out) and 1 to 16 `lines`, each a line id or a line role name |

and optionally `assign`: 0 to 32 of `{"line", "part"}`, moving one line, by its id or its role name, to one part (a part id; with an ensemble, a slot's part id). A refusal is `URSATZ_ERR_REQUEST` at `/arrangement/ensemble` ("no ensemble '<x>'"), `/arrangement/parts/<i>/instrument` ("no instrument '<x>'") or `/arrangement/assign/<i>/part` and the like. The schema is in the request schemas.

## Which part plays a line

A line is a melody, a bass, or an inner voice named by the plan's `lines` table ([lines.md](lines.md); an inner voice with no entry is an `accompaniment` line). For each line, in movement order, the part is: the one an `assign` names (by the line's id first, then by its role), else the first part that lists the line's id (`inner-31`), else the first that lists its role name (`harmony-line`), else the first that lists `accompaniment`. A line with none is refused: "line inner-1 (accompaniment) has no part". A part no line goes to is not made (a horn band with no harmony line has no Horns track).

Each part is made from its instrument: the General MIDI program, the number of staves (a piano has two), the percussion flag of a drum kit; the players are the slot's. Its lines are one whole-line assignment each, voice 1, 2 and so on in the order of the lines. On a part with two staves a bass or accompaniment line, or a line whose mean pitch is below middle C, is on staff 2.

## With no arrangement

A plan with a line of the role `drums` is written as a part `piano` (every other role) and a part `drums` (the kit `general-midi.instrument.percussion`). A plan with neither has the one piano part, byte for byte as before.

## Export

`composer_api_export` reads `arrangement` before it renders (the plan's own `scoring` is used when the request gives none, and the arrangement of the request is kept by `plan_file`), and three more members:

| Member | Meaning |
|---|---|
| `part` | the id of one part: the MIDI and the MusicXML hold that part alone. A part the arrangement does not make is refused at `/part`: "no part '<x>'" |
| `parts` | `true` adds `"parts": [{"id", "name", "instrument", "program", "percussion"}]` to the response, the parts the arrangement makes |
| `realization` | `true` adds `"realization"`, the [realization document](../../library/docs/modules/realization.md) of the arranged work: lines, parts and scoring |

## Example

```json
{"schema": "ursatz-theme-request", "schema_version": 2, "into": "sentence", "key": "C", "material": "major",
 "meter": "4/4", "bars": 8, "cadence": "PAC", "seed": 1, "midi": true,
 "motives": [{"id": "A", "form": "full", "degrees": "1:e 3:e 5:e 3:e 1:q 5:q"}], "slots": {"basic": "A"},
 "arrangement": {"ensemble": "general-midi.instrument.horn-band", "assign": [{"line": "bass", "part": "bass"}]}}
```

writes a MIDI file of the conductor and three tracks, Trumpets (the melody, program 56), Bass (33) and Piano (the accompaniment, 0). Add `"lines": {"harmony": {"side": "below"}}` ([lines.md](lines.md)) and the Horns (60) play the harmony line too.
