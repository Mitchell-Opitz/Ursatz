# Frontend

How the frontend is organized, the score layers and the score geometry. [Docs index](README.md).

Plain static HTML, CSS and JS modules served by the backend from `frontend/public/`.
No framework or build pipeline. Theming lives entirely in `style.css` as CSS
custom properties on `:root`, so a theme picker can swap colors without
touching markup or the views. Frontend logic makes no styling decisions.

## Modules

The frontend is ES modules (R-652): `frontend/package.json` has `"type": "module"`, every file in `public/` has `import` and `export`, and no file reads another's top-level name. `index.html` loads the classic OSMD script (its UMD global) and then `<script type="module" src="main.js">`; the soundfonts stay scripts that `score/sound-sources.js` adds when a sound is first needed: the piano, eight General MIDI sounds and the drum kit, vendored in `public/vendor/soundfonts/fluidr3-gm/` ([playback.md](views/playback.md)).

| Folder | Holds |
|---|---|
| `core/` | `api.js` (the page's JSON calls: `fetchJsonResult`, `commandResult`, `queryResult`), `request.js` (the one fetch of JSON, `sendText` for a score or an export, requests, the versions the page holds), `commands.js` (`sendCommand`, `commandRequest`, `commandObject`: every change the page makes is a command object posted to `/api/workshop/command` with the actor `michelle` and the `base_version` the page holds for the target; a file goes as the body with the command in `X-Ursatz-Command`), `events.js` (one `EventSource`), `backend-jobs.js` (follows a job), `vocabulary.js` (the Composer's words, loaded once: its meters, `defaults` and lists; the models keep no default meter, no list of theme form members and no category order of their own), `upload-queue.js`, `values.js` (`isPlainObject`, `isClaim`, `isClaimArray`, `text`, `wholeNumber`, `itemUrl`) and `dom.js` (`el(tag, cls, text)`): helpers exist once |
| `models/` | the pure models, no DOM: `materials-model.js`, `themes-model.js`, `pieces-model.js`, `motive-links-model.js`, `harmony-lab-model.js`, `lines-model.js` (the panel's choices as `lines`, the arrangement and the piano's `keyboard`), `passes-model.js` (the passes panel's choices as `passes`, its rows and report), `project-model.js` (the project.motifs params and the rows of the tracks and the motifs table), `patterns-model.js`, `presets-model.js`, `piece-metadata.js`, `analysis-tabs.js`, `variant-tree.js`, `family-model.js` (the Family tab's query params and rows), `workspace-state.js`, `notation-panel.js`, `settings-panel.js`, `style-view.js` |
| `views/` | the DOM views: `shell.js` (tools, sidebar, panels, boot), `library.js`, `analysis.js`, `collections.js`, `styles.js`, `library-parts.js` (the piece table and filter constants those share), `materials-view.js`, `materials-common.js`, `motif-detail-view.js`, `theme-detail-view.js`, `themes-view.js`, `pieces-view.js`, `variant-tree-view.js`, `family-view.js`, `motif-compare-view.js`, `motif-combine-view.js` (Combine on the motif page's Other tab), `subjects-view.js`, `motive-links-view.js`, `harmony-lab-view.js` (the Harmony Lab: the palette, the bars, Hear, keep as my schema, apply), `patterns-view.js` (the Patterns page: the patterns, Hear, extract, keep), `lines-view.js` (the Lines and instruments panel of the theme and piece pages, [lines.md](views/lines.md)), `passes-view.js` (the Passes panel of the Work page, [passes.md](views/passes.md)), `project-view.js` (the Project page, [project.md](views/project.md)), `presets-view.js` (the Presets page: her transformation presets, keep, apply), `grouped-panel.js` (the sidebar's collapsible groups, used by `tags-panel.js` and `subjects-panel.js`) and `export-control.js` |
| `score/` | the score workspace and what it draws and plays: `score-workspace.js`, `transport.js` (the playback transport: controls, audio, cursor, follow, seek, ending, tempo, the Sound menu; a note's loudness is 0.7 at velocity 64 and scales with its `velocity` up to 1, R-798), `score-layers.js`, `score-geometry.js`, `score-overlay.js`, `score-notes.js`, `inspector-model.js`, `inspector-view.js`, `playback-engine.js` (a played note carries the playback's `velocity` when it has one), `instruments.js`, `sound-sources.js`, `reverb.js` |

Views do not import the shell or each other in a cycle. What a view needs from the page (the content area, the move to the Analysis view, to another tool or to an item) it reads from `views/shell-context.js`, which the shell fills once at boot (`setShell({contentEl, showAnalysis, openItem, setActiveTool, activeToolId, leaveWorkspace, drawScore, fetchExportText, notifySubjectsChanged, setTagsActive, refreshTags, selectTool, showCollections})`); a test sets a fake. The pieces the materials views share are in `materials-common.js`, which the detail views, the themes and pieces views and the hub `materials-view.js` all import. `check-frontend-theory.sh` scans `public/` recursively for the music-theory names that live in the apps.

A call that changes something is `Commands.sendCommand(name, {target, params, file, filename})`, which resolves like `sendRequest` (`{ok, status, data}`, a `202` job answer included), so a refusal is read at `data.path`; the models build the requests (`commandRequest`) and the views send them. The versions list of an item (`buildVersionsList`, `views/materials-common.js`) shows View and, on every version but the current one, Restore, which sends `item.restore` with the version and opens the item again.

The views follow the workshop instead of polling: `core/events.js` holds one `EventSource` on `/api/events`; the shell reloads the open Library table, materials view, collection view, subjects panel and motive link runs on the events that say what they show changed (300 ms debounce, and everything on `reset`).

The Corpus tool is shown as "Collections" in the sidebar and view title; the
API, module and route names stay `corpus`.

The Library, a collection's detail and the add-pieces picker share one table
(`buildPieceTable` in `views/library-parts.js`): a select column, Title, Composer, Source,
Tags and Actions.

- **Cards**: name, a one-line description, "<n> pieces" and the top 3
  composers and top 3 tags among the collection's pieces (from `GET /api/analyzer/groups?collection=<id>`). The `⋯` button
  opens Rename, Edit description and Delete (the confirm names the
  collection; its pieces are not deleted). The header form takes a name and
  an optional description.
- **Detail**: the title and description each have an inline editor. The
  table lists the members with search, Composer, Source and Tag filters:
  the filters are queries on the collection (`GET /api/analyzer/pieces?collection=<id>&...`, the filter selects
  come from `GET /api/analyzer/groups?collection=<id>`), the search narrows the answer in the page. Row actions are Open (analysis) and Remove from
  collection; checked rows can be removed together.
- **Add pieces**: opens a picker with the Library filters (applied by the
  backend) over pieces not yet in the collection. `Add selected (n)` and
  `Add all matching (n)` each send one `collection.add-pieces` command with
  `piece_ids`; the result reads "Added 5, 2 were already in it".
- **Save as collection**: shown in the Library while a filter is on. It
  creates a collection named from the filter ("John Field", "Tag: whimsical",
  parts joined with " · ") and adds every shown piece in one request, then
  opens it. The collection is a snapshot and does not follow later tag
  changes; the sidebar Tags panel is the live grouping.
- **Build style**: builds a style (a StyleModel learned from pieces, see
  Styles routes) from a set of pieces. The button appears in three places:
  the Library while a filter is on (next to Save as collection), a
  collection's detail, and on each Tags panel row (a small ♫ button shown on
  hover and focus, labelled "Build style from <row>"). It opens an inline name
  prompt prefilled with the default name ("Composer: X", "Source: X",
  "Tag: x" joined with " · ", "Collection: <name>" or "Selected pieces");
  Build sends the command `style.build` as a job (`BackendJobs.runJob`) and the button reads "Building..." until
  the job ends. A plain composer, source or tag filter builds from that filter;
  Unassigned, Untagged and search have no backend form, so those build from
  the ids of the pieces shown. A failure shows under the button.
- **Styles**: a section under the collection cards listing each style with
  its name, source ("Tag: whimsical"), piece count and updated date, and the
  actions Open, Rebuild (replaces the style in place from today's pieces) and
  Delete (confirm). A finished build opens the style detail with a result line
  ("Built from 12 pieces, 2 skipped").
- **Style detail**: the source and counts, the pieces used (each a link to its
  analysis), the skipped pieces with the reason, and what the style learned:
  for each dimension and category the most common labels as a bar of
  `count/total` with the fraction as text, then "and <n> more".
  The four motive categories read "Motive degrees", "Motive intervals", "Motive rhythms" and "Non-chord tones in
  motives"; the rhythm categories `tempo` and `note-density` read "Tempo (quarter notes per minute)" and "Note
  density (attacks per beat)". A style built from a brief reads "Brief" as its source (briefs are made in the Themes
  view; the Collections view builds none).

## The Work page's structure editor

The Pieces tool is named Work (R-805). For a game loop piece its strip and section editor (`views/pieces-view.js` over `models/pieces-model.js`) edit the structure the Composer reads (R-797, R-798, R-803); the page holds no music, the moves, smoothness words and forms are the Composer's and the workshop's.

- **Adding sections.** The selected section has Add before, Add after and Add connecting phrase after under the strip. A section is inserted next to the selected one and kept inside its part's order (`addSection` with `{before: id}` or `{after: id}`); a connecting phrase (`connectAfter`) is a 4-bar body section with `connect` `{"smoothness": "smooth"}` and the region of the section after it (home when there is none). The strip draws a connecting phrase dashed and tinted.
- **Connection and accents.** An intro or body section has a Connecting move select (the vocabulary's `connect_moves` and "No connecting move"), a Smoothness select (`connect_smoothness`) and one accent toggle for each eighth of the bar (eight in 4/4, six in 3/4 and 6/8), written as the onset in beats (`"0"`, `"3/2"`). The body keeps `connect` and `accents` only when set, so a piece saved before is unchanged.
- **A harmony from the Harmony Lab** (`{"$item": ...}`) is kept as it is when the piece is saved and shown read-only ("from the Harmony Lab").
- **Refused fields.** A refusal at `/sections/<i>/<member>` (or under `/request`) selects that section and marks the field of the member (`fieldForPath` names `section.<member>`, `sectionIndexOfPath` the section).
- **My forms.** Save as my form beside Save as new version takes a name and a slug and sends `knowledge.keep-form` for the shown version (only a saved game loop makes a form). The Form select lists `knowledge.forms` under "My forms"; choosing one gives the piece the form's meter and sections, each empty (`withHerForm`). A new piece in the Pieces list can start from one: `item.create` with `form`.

- **A section's blueprint (R-806).** Under the result of a composed game loop, a section whose row has a `blueprint` (a blueprint section, or a connecting phrase) gets a table of its bars: a text cell for each of chords, rhythm, job, anchors (`<at> <pitch>` pairs, comma between) and events (`<at> <type>`). An empty cell leaves the bar open there. Keep this blueprint (`keepBlueprintCommand`) sends `section.set` with `blueprint` over the version shown and the page reloads the new version; a refusal at `/params/blueprint/bars/<n>/<member>` marks that cell. A member of a bar the table does not edit is written back as it was.
- **A section's settings.** The section editor ends with a Settings panel (`views/settings-panel.js` with a `sectionId`): `settings.resolve` with the item and the section, each setting that is not at its default with its source (`this section` for the section scope's), Unset for those, and a key select (the melody and development keys of `settings.keys`, the ones a section scope takes), a value and Set (`settings.set` into `section:<item>/<section>`). A value is typed by its key's kind: a whole number, on or off, words, `n/d`.

## The Settings section

The theme page's Advanced part ends with a closed `details` Settings (`views/settings-panel.js`, [settings](../../workshop/docs/settings.md)). Opened, it sends `settings.resolve {item_id}` through `queryResult(name, params)` (a JSON POST to `/api/workshop/query/<name>` that resolves `{ok, status, data}` like `fetchJsonResult`) and shows the taste profile in use, one row for each setting that is not at its default with where it comes from (default, style, taste profile, project, this theme, this request, explore), and the overrides. The box "Ignore my taste profile for this theme" reads the item's off list (`settings.scope`), sends `settings.switch {scope: "item:<id>", off}` with `taste` added or removed and its other words kept, and resolves again; the section also resolves again on `settings-changed`. `models/settings-panel.js` (pure) words the sources, the values and the taste line and holds no setting's name. Editing values and a Settings or Listening page come later.

## Export control

`frontend/public/views/export-control.js` (`ExportControl`) is the shared Export button. `ExportControl.create({fetchText,
filename, withRange})` returns an element with Export, then Copy (clipboard, or a hidden textarea and
`execCommand("copy")`; reads "Copied" for 2 s) and Download .txt, and From and To inputs when `withRange`. The
helpers `exportFilename(name)` and `rangeQuery(from, to)` are pure. The control builds no line of the text: the
backend returns the Analyzer's export ([format](https://github.com/Mitchell-Opitz/Ursatz-Analyzer/blob/main/docs/text-export.md)).

## Score layers

`frontend/public/score/score-layers.js` (`ScoreLayers`, no DOM) is the data
model of the claim layers drawn on the score. Each layer turns sections of
the analysis document into items `{key, layerId, text, label, start, end, at,
noteIds, style, claim, parent}`, with `start` and `end` in whole notes from
the piece start. A layer has one of three kinds: `ribbon` (a bar over the
claim's span in a lane above or below the staff), `mark` (a short label at
one point in a lane) or `notes` (the claim's noteheads colored, no lane).

| Layer | Group | Kind | Color | Items from |
|---|---|---|---|---|
| Keys | Harmony | ribbon above | `#1f6fd1` | `keys.regions` |
| Key changes | Harmony | ribbon above | `#7b4fd8` | `tonicizations` (dashed), `modulations` (solid) |
| Chords | Harmony | mark below | `#0b7a70` | `chords`, the Roman numeral at the span start |
| Cadences | Harmony | mark above | `#d0342c` | `cadences`, abbreviated (PAC, IAC, HC, ...) at the arrival |
| Non-chord tones | Harmony | notes | `#8a6a00` | `non_chord_tones` |
| Prolongations | Harmony | ribbon above | `#3b8a2f` | `prolongations` |
| Progressions | Harmony | ribbon above | `#b5530a` | every `progressions[].occurrences[]` |
| Form sections | Structure | ribbon above | `#3f4b5e` | `form.sections` |
| Themes | Structure | ribbon above | `#c2185b` | `themes` |
| Phrases | Structure | ribbon above | `#006f99` | `phrases` and their `subphrases` (thin) |
| Motives | Structure | notes | `#a2369a` | every `motives[].occurrences[]` |
| Schemas | Structure | ribbon above | `#7a5a3a` | `schemas` |
| Texture | Texture and melody | ribbon above | `#5f6b00` | `texture` |
| Melody | Texture and melody | notes | `#2c3fa8` | `melody` |

Any other top-level section holding claims (objects with `span` or
`location`), directly or in arrays inside an object, becomes an Other layer
(`other:<section>`, gray `#6b7280` ribbon above), so a new Analyzer section
shows up without a GUI change. `schema_version`, `metadata`, `meter`,
`notes`, `chord_vocabulary`, `harmonic_rhythm`, `outer_voices`, `markings`,
`voice_leading` and `rhythm` are never layers. Overlapping ribbons are packed
into at most four rows; the rest are flagged as overflow. When two notes
layers share a note, the one higher in the table colors it.

Which layers are on is remembered in `localStorage` under
`ursatz.scoreLayers.v1` as a JSON array of layer ids. Nothing is on by
default; the presets are Harmony (keys, key changes, chords, cadences) and
Structure (form, themes, phrases, cadences). Ids a piece lacks are kept for
the next piece.

## Score geometry

`frontend/public/score/score-geometry.js` (`ScoreGeometry`) turns positions
into places on the rendered score. `extractLayout(osmd)` reads OSMD once into
a plain layout, in CSS pixels from the OSMD SVG's top-left:
`{unit, systems: [{index, top, bottom, left, right, measures: [{number, start,
end, x, width, entries: [{t, x}]}]}]}`. Every other function takes that
object, so tests use hand-built layouts. Times in a layout are OSMD absolute
timestamps in whole notes.

- `xAt(layout, t)` gives `{system, x}`; inside a measure x is interpolated
  between the staff entries. `tAt(layout, system, x)` is its inverse.
- `spanSegments(layout, t1, t2)` gives one segment per system a span
  touches; a segment that continues on the next system is open at that end.
- `calibrateOffset(pairs)` returns the timeline offset, the median of
  `osmd - ursatz` over the first 50 matched notes, plus the number of pairs
  that disagree. OSMD time is the Analyzer position plus the offset, which
  absorbs pickup measure numbering.
- `laneStack(lanes)` stacks lanes from the staff outward, 18 px per row, 4 px
  between lanes and 8 px before the first. Above the staff, nearest first:
  cadences, Other layers, progressions, prolongations, key changes, keys,
  texture, schemas, phrases, themes, form sections. Chords go below.
  `systemSpacingUnits` converts the stack heights into OSMD
  `MinimumDistanceBetweenSystems` and `PageTopMargin`, never below the
  defaults.
