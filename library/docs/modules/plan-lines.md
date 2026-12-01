# The lines, the scoring and the keyboard of a plan (R-818, R-819, R-832)

Three optional members of the plan file (format 6, written after `texture`, absent for a plan that has none, so such a plan writes the same bytes as before). Code: `library/plan/plan_lines.h`, `plan_lines.c`, `plan_json_lines.c`; schema: `library/plan/schema/plan.v6.schema.json`.

## `lines`

The inner voices of the plan that are lines of their own: `[{"voice": 31, "role": "harmony-line", "name": "harmony line"}]`. `plan_set_lines(plan, &lines)` sets them (NULL or a count of 0 clears), `plan_lines(plan)` reads them (NULL when none). The melody and the bass are the plan's own lanes and have no entry. A realization names each inner voice a line by its role and name; a voice with no entry is a line of the role `accompaniment`.

The voice blocks the Composer uses (R-818):

| Voice | Line |
|---|---|
| 1 to 8 | the accompaniment, or the chords layer (the voices of one pattern: bass, then the chord notes) |
| 11 to 18 | the arpeggio layer |
| 21 to 28 | the pad layer |
| 31 | the harmony line |
| 32 | the counter-melody |
| 41 and up | the drums, one voice for each drum of the groove |

Checks (`PLAN_ERR_BAD_PAYLOAD`, nothing changed): at most 32 lines; a voice from 1 to 63, each used once; a role of lowercase words joined by single hyphens, under 24 characters (the plan does not know the twelve role names: the Composer checks them); a name of 1 to 47 characters.

## `scoring`

Which performer part plays which line when the plan is exported: `{"ensemble": "<id>"}` (a K12 ensemble template by id) or `{"parts": [{"id", "instrument", "name"?, "lines"}]}` (a part list: an id, a K12 instrument by id, an optional name and the lines it plays, each a line id or a role name), and in both forms `"assign": [{"line", "part"}]` when not empty (one line to one part, by line id or role). `plan_set_scoring` (NULL clears) and `plan_scoring` as for the lines.

Checks: exactly one of a non-empty `ensemble` and `parts` (1 to 16); a part id of `^[a-z][a-z0-9-]*$`, a non-empty instrument, 1 to 16 non-empty lines, a name that may be empty; at most 32 assignments, each with a non-empty line and part; every text under 64 characters. The plan does not look the ids up: the Composer does (the arrangement, R-819).

## `keyboard`

How a piano part is written (P75, R-832): `{"hands": "lines" | "fit", "pedal": "none" | "chords" | "pattern"}`, both members required. `hands` `lines` keeps each line on the staff the scoring gives it; `fit` fits the notes to two hands (`keyboard_fit`, [keyboard.md](keyboard.md)). `pedal` `none` writes no sustain pedal, `chords` one marking per chord, `pattern` follows the `pedal` of the accompaniment pattern each bar uses (K11, R-829). A plan without the member is written as before: the staves the scoring gives and no sustain pedal (a piece request writes the member, B6).

`plan_set_keyboard(plan, &keyboard)` sets it whole (NULL clears; a value outside the two enums is `PLAN_ERR_BAD_PAYLOAD` and nothing changes), `plan_keyboard(plan)` reads it (NULL when none). The render reads it in P75 B5 and the piece request writes it in B6.

## In files and copies

The writer puts `lines`, `scoring` and then `keyboard` after `texture`; the reader takes them after the lane spans and refuses a bad one at its place (`lines[1].voice`, `scoring.parts[0].lines[2]`, `scoring.assign[0].part`, `keyboard.hands`, `keyboard.pedal`) with the check's reason. `plan_clone` copies all three. `plan_lines_problem` and `plan_scoring_problem` give the first refusal and its path for a caller that wants the reason.
