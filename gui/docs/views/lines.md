# Lines and instruments

The Lines and instruments panel of the theme page (R-825). [Docs index](../README.md).

The Theme tab of a composed theme ends with the panel, below the score (`views/lines-view.js` over `models/lines-model.js`, mounted by `theme-detail-view.js`). It adds lines of their own beside the theme's melody, bass and accompaniment ([lines](../../../composer/docs/lines.md)) and gives the lines to performer parts ([arrangement](../../../composer/docs/arrangement.md)).

## Controls

| Control | Writes |
|---|---|
| Harmony line: off, below or above the melody; Prefers thirds or sixths; Break in (`cadence` and bar numbers, such as `cadence 3 7`) | `lines.harmony` `{side, prefer, break}` |
| Counter-melody: off, below or above | `lines.counter_melody` `{side}` |
| Drums: none or a groove | `lines.drums` `{groove}` |
| Accompaniment layers: up to four, each a pattern and optionally its own layer (`chords`, `bass`, `arpeggio`, `pad`) | `lines.layers` |
| Played by: one piano, an ensemble, or parts of my own (an id, an instrument and the lines it plays, such as `melody harmony-line`) | the arrangement: `ensemble`, or `parts` |
| Piano: a checkbox "Playable piano"; with it ticked, Hands (Playable, By line) and Pedal (As each pattern says, At every chord, None) | the request's `keyboard` `{hands, pedal}` (API 4.16, R-833: `fit` or `lines`, and `pattern`, `chords` or `none`); unticked, no member |

The grooves, ensembles and instruments are the entries `knowledge.find` answers (kind `pattern` and subtype `groove`, kind `instrument` and subtype `ensemble`, kind `instrument`), the layer patterns are `knowledge.patterns`. The panel holds no id of its own. It starts from the `lines`, `arrangement` and `keyboard` of the version's request (`body.request`).

## On the piece page

The result of the current version of a piece on the Work page has the same panel (R-849, `mountLinesPanel`), in place of the Piano panel it had. It starts from the `lines`, `arrangement` and `keyboard` of the version's request, and Apply sends the same commands (`lines.set` is allowed on a piece). Saving the piece's form keeps the three members. A version that is read only has no panel.

## Apply

Apply sends, in order, `lines.set` (the lines on; nothing on clears them), `lines.arrange` (the ensemble or parts; one piano clears the arrangement), `lines.keyboard` (the piano group; unticked clears the member) and `item.compose` with `seed` the seed of the version the panel started from (read from its `result.json`), so the melody stays. Each command is made against the version the one before made. A refusal (for example a 4/4 groove on a 3/4 theme) is said under the controls with its path and nothing more is sent; success draws the page again with the new version.

## Playability

Under the parts table, the findings of the version's playability check (R-833): the `playability` of its `result.json`, each finding's message on a line, or "No playability problems" when there are none. A version whose request has no keyboard member has no `playability` and nothing is listed.

## Parts table

Under the controls, a table of the version's parts from `realization.json` (`item.file`): each part with its instrument, General MIDI program and the lines it plays. A version that was not composed with an arrangement shows the one piano and, with drums, a drum kit.

## Downloads

A composed theme's result links Download MIDI and Download MusicXML (`files/theme.mid`, `files/theme.musicxml`): the files hold a track and a part for each performer. Per-part files are `ursatz render <plan> --parts` ([arrange.md](../../../cli/docs/arrange.md)); the page has none.
