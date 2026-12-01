# The sustain pedal and the hands of a piano part (P75, R-832)

A plan may carry `keyboard` choices that change how its piano part is written at export. [Back to the Composer docs](README.md)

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
