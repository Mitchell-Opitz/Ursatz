# Passes

The Passes panel of the Work page (R-845, R-846, R-849). [Docs index](../README.md).

The result of the current version of a game loop piece has the panel under the Lines panel (`views/passes-view.js` over `models/passes-model.js`, mounted by `pieces-view.js`). The model holds no theory: the dynamics and the energies are the vocabulary's `dynamics` and `passes_energies`, read by name. A sized form's result and a version that is read only have no panel.

## Controls

| Control | Writes |
|---|---|
| Passes: No passes, 2, 3 or 4 | `passes.count`; No passes sends `{}` |
| Energy: the vocabulary's shapes (rise, hold, fall, peak) | `passes.energy` |
| Peak: a pass, for the peak shape | `passes.peak` |
| Dynamic 1 to n: Default or a level | `passes.dynamics` |
| Line rows: a row for each line of the version's realization, with a checkbox for each pass, Intro and Ending | `passes.lines`: `{line, plays, intro, ending, octave}` |
| Octave: Lower, Same or Higher, for each pass of a line that is not drums | `octave` |

A row left at its defaults is not sent. The lines are the realization's line ids and names (`item.file` of `realization.json`).

## Apply

Apply sends `lines.passes` (`{passes}`, or `{}` for No passes) and then `item.compose` with `seed` the seed of the version the panel started from, so the melody stays. A refusal is said under the controls with its path and nothing more is sent; success draws the page again with the new version.

## Report

Under the controls, a table of the result's `passes`: the pass, its dynamic, the lines it plays and its intensity (a number with two decimals and a text bar of up to 20 `#`, or a dash when null), then "The energy holds" or "The energy does not hold".

## Playback

The loop plays every pass: the body ends at the summary's `loop.body_end`. The ending version has one pass, so its body ends at another place; the engine's `ending.from` (`playEnding(timeline, bodyEnd, from)`) is where in the ending timeline it starts, and the page sends it when it differs from `bodyEnd`.
