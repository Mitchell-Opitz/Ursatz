# Section controls in the Pieces view

The controls a section has beside its fill (R-610, Composer API 1.19). They are in the body's section members and in the request; the
Composer reads and checks them. The frontend names no theory.

## Region

`region` is absent or null (as the form has it), `"home"`, `{tonic, material}` (a key) or `{relation, anchor}` (a relation of the
Composer's vocabulary `relations` to a section's key; `anchor` is `home` or a section's id or, in an overlay, its name). The view shows
"Key of the section": As the form has it, Home, A key or A relation. Each member is text of at most 64 characters. The save route
refuses any other shape; the Composer refuses a key or relation it does not know when it composes.

## Harmony

`harmony` is absent or null, `{progression, cells?}` (numerals as text, 1 to 8 cells for each chord), `{schema}` (a name from the
vocabulary's `schemas`) or `{chords: [{bar, text}]}` (1 to 16 chords, `bar` from 1 in the section). The harmony stage fills what the
harmony leaves of the section. A stored `fill` of kind `progression` is read as `harmony.progression` with an empty fill
(`workshop_material_body_migrate`); a section that has a harmony keeps it and loses the fill's numerals.

## Overlays

A sized form (rounded binary, ternary, variations and the others with sizes) has no sections of its own. Its body `sections` are
overlays: `{name, region?, harmony?, accompaniment?, fill?}`, `name` a section of the size the piece picks (by `bars` and `count`, else the default),
each once. A fill is a motif with a motive of its own, a theme, or none. A theme fill names the copy of its plan by the section's name
(`theme-<name>.plan.json`). The request holds them as `sections` of a piece request with a form; a piece without overlays sends none.

## Accompaniment of a section

A section has an Accompaniment select (API 4.16, R-834, R-837): the first choice, "The piece's" (value empty), writes no member; the others are the vocabulary's `accompaniment_patterns`, written as `{"pattern": <word>}` on a game loop section and on an overlay of a sized form. A sized form's section that returns another has none: it takes the pattern of the section it returns. The Composer refuses a pattern beside the section's accents or the piece's voicing, which the checks report at the section.

## Dynamic of a section

A section and an overlay have a Dynamic select (API 4.17, R-844, R-849) beside the Accompaniment select: None (no member) and the vocabulary's `dynamics` by name (pp to ff). The choice is the section's `dynamic`; a word the vocabulary lacks is not written. Saving the form keeps it, and the `lines`, `passes`, `arrangement` and `keyboard` members of the request.

## Lines panel

The result of the current version of a piece has the Lines panel of the theme page ([lines](lines.md)) and, for a game loop, the Passes panel ([passes](passes.md)). A version that is read only has neither.

## Blueprint fill

A section of a game loop can be filled by a blueprint: `{kind: "blueprint", blueprint, motive?}` in the request, where `blueprint` is the bars the section is composed from (kept as the workshop holds it, written by `section.set` with `blueprint` or by Keep this blueprint) and `motive` the motif the section starts from (`{"$item": {item_id, version}}`; `section.set` with `motive` writes it). The editor keeps both: `fillFromRequest` reads them as `{kind: "blueprint", blueprint, item_id?, version?}`, `fillFromBody` and `fillFromState` keep that form, and `fillToRequest` writes `{kind: "blueprint", blueprint, motive}` (`motive` null when it has none). Fill with Blueprint starts from the section's own blueprint (null when it has none, which the Composer refuses at the section's field) and passes a motif fill's motif on, as `section.set` does; the motif picker is shown for it. An overlay of a sized form takes no blueprint, so Blueprint leaves an overlay's fill empty.

## Result

The result's section table has a Region column (the key each section is in) and a Harmony column (given or found).
