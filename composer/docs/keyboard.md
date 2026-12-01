# The sustain pedal, the hands and the playability of a piano part (P75, R-832, R-833)

A plan may carry `keyboard` choices that change how its piano part is written at export, and a request may set them and ask for the playability report. [Back to the Composer docs](README.md)

## The plan member

`plan_set_keyboard` (library/plan/plan_lines.h) sets `{hands, pedal}`; the plan file writes it as `"keyboard": {"hands": "lines" | "fit", "pedal": "none" | "chords" | "pattern"}` after `scoring` (see [plan-lines.md](../../library/docs/modules/plan-lines.md)). A plan without it is written as before: the staves the scoring gives and no sustain pedal. The render copies it into `RenderedPlan.keyboard` (`has_keyboard`).

## What a render carries

`plan_render` collects what the pedal is written from, outside material and seam sections:

- `chords`: the span of each harmony lane span, in start order;
- `accompaniments`: each inner voice span with an accompaniment constraint, in start order, with its pattern word and, for the pattern `entry`, its K11 entry id.

## The pedal

`rendered_plan_work` calls `movement_keyboard` (`composer/src/render/movement_keyboard.c`) after the lines are scored, when the render has keyboard choices. For each part whose K12 instrument has a sustain pedal and unless `pedal` is `none`, it adds sustain markings to the performer part:

- `chords`: one marking per chord span, clipped to the end of the piece. A chord that starts before the last marking ends, and an empty one, are skipped.
- `pattern`: only for a chord that starts inside an accompaniment whose K11 pattern has `pedal` `chord` (the entry of `pattern_id`, else the entry of the four words, `plan_accompaniment_entry_id`), clipped to that accompaniment's end. The block and arpeggiated patterns and three of the Michelle patterns ask for a pedal; the Alberti and oom-pah patterns and the others do not.

The MIDI writer turns a marking into controller 64 at 127 and then at 0 on the part's channels. The MusicXML writer writes `<pedal type="start"` and `<pedal type="stop"`.

## The hands

With `hands` `fit`, each part whose instrument has keyboard fields is then fitted to two hands by `keyboard_fit` ([keyboard.md](../../library/docs/modules/keyboard.md)), under the pedal just written: a pedal frees the notes it holds, so fewer notes are cut. With `lines` the staves are those of the piano reduction (a melody on staff 1, a bass and an accompaniment on staff 2).

A refused marking or fit is `PLAN_EXPORT_ERR_NOT_REPRESENTABLE` ("the pedal of part <id> cannot be written", "the hands of part <id> cannot be fitted").

The test `test_keyboard_render` pins it on a block-chord theme and a ternary piece in Alberti bass (`composer/tests/fixtures/keyboard`).

## The request member (API 4.16, R-833)

`keyboard` is a member of the theme request, of the piece request (read like `arrangement`, so the refusals are at `/request/keyboard/...`) and of the export request. It is `null` (the same as leaving it out), or an object of two optional members:

| Member | Values | Meaning |
|---|---|---|
| `hands` | `fit` (default), `lines` | `fit`: each hand is given what it can play, the notes moved between the staves and octaves where needed, melody notes never changed. `lines`: the notes stay on the staves the scoring gives them. |
| `pedal` | `pattern` (default), `chords`, `none` | `pattern`: a sustain pedal marking on each chord inside an accompaniment whose K11 pattern asks for one (`pedal` chord: block, arpeggiated, arpeggio-eight, arpeggio-wave and planed-chords); none for alberti, oom-pah and the other patterns. `chords`: one marking per chord. `none`: no pedal. |

An empty object is `{"hands": "fit", "pedal": "pattern"}`. Any other member is refused at `/keyboard` ("keyboard takes hands and pedal"), a value that is not one of the words at `/keyboard/hands` or `/keyboard/pedal`, and a value that is not an object at `/keyboard`.

An export request's `keyboard` replaces the plan's own before the render; left out, the export writes the plan's choices (and a plan with none is written without a pedal or a fit, as before).

## The response member (API 4.16, R-833)

With `keyboard` in the request, the theme, piece and export responses have `playability`: the findings of the playability check (R-830) on every part of the work the render makes, as a list that is empty when nothing is found:

```json
{"part": "piano", "rule": "hand_stretch", "bar": 2, "beat": {"numerator": 1, "denominator": 1}, "staff": 2,
 "message": "the left hand spans 14 semitones at bar 2, beat 1; its hand span is 12"}
```

| Member | Meaning |
|---|---|
| `part` | the id of the performer part |
| `rule` | `out_of_range`, `hand_stretch`, `hand_crowd`, `hand_crossing` or `shared_key` (the K13 observations `ursatz.rule.<code>`) |
| `bar`, `beat` | where it is: the bar as the meter map counts it (1 for the first full measure, 0 for a pickup) and the beat from 1 as a ratio |
| `staff` | the hand (1 right, 2 left), or the staff of the note |
| `message` | the entry's message with its places filled; a note is named with its octave as the part spells it |

The findings are reported and never changed. With `hands` `fit` and the pedal as the patterns ask, the pieces of the P75 sweep have none.

## Example of a request

```json
{"schema": "ursatz-theme-request", "schema_version": 2, "into": "period", "key": "C", "material": "major", "meter": "4/4", "bars": 8,
 "cadence": "PAC", "development": "balanced",
 "motives": [{"id": "A", "form": "full", "degrees": "3:q 2:e 1:e 2:q 3:q | 5:h 4:q 3:q", "pickup": "0", "harmony": null, "features": [], "role": "melodic"}],
 "slots": {"basic": "A"}, "accompaniment": {"pattern": "block"}, "seed": 1, "midi": true,
 "keyboard": {"hands": "fit", "pedal": "pattern"}}
```

The MIDI file holds controller 64 on the piano's channel, the plan file has `"keyboard": {"hands": "fit", "pedal": "pattern"}` and the response has `"playability": []`.
