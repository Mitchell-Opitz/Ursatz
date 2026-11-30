# Section blueprints

A game loop section filled by a blueprint (API 4.13, R-799): the section's chords, rhythms, anchors and events come from a blueprint written bar by bar, as a theme's do in a [theme request](blueprints.md). Back to the [docs index](README.md); the request member is in [piece-request.md](piece-request.md#fills).

## The fill

`"fill": {"kind": "blueprint", "blueprint": {"bars": [...]}, "motive": ..., "into": "sentence", "hybrid": ..., "construction": ...}`. The blueprint is the theme request's `blueprint` member without its `climax` and `accompaniment` ([blueprints.md](blueprints.md)): each bar's `chords`, `melody` or `rhythm` or `job`, `anchors`, `events`, `bass` and `inner`. `motive` and `into` are a motif fill's; `construction` makes a section of 3 to 16 bars (4 or 8 without it). The section is 3 to 16 whole bars from a barline with no pickup, takes no `harmony` (the blueprint gives its chords per bar) and a blueprint with a climax is refused.

The request is refused at `/request/sections/<i>/fill/blueprint/...` as the theme request is at `/blueprint/...`, and at the fill for a section that is not 3 to 16 whole bars (`a blueprint fills a section of 3 to 16 whole bars`), a blueprint with a climax (`a section's blueprint has no climax`) or a bar list the ideas of the pairing do not fit.

## The build

For each blueprint section the plan build (`section_blueprint.c`) does what the theme API does for a theme:

1. the blueprint is drawn once with the run's seed plus 64 for each section before it (`piece_blueprint_draw`, then `grow_blueprint_draw`'s own seed + 9): each bar's rhythm, the idea motives after the basic idea whose bars give rhythms and, when the section brings no motive, the basic motive, which becomes the section's own motive in the material (`own <id>`);
2. the draw's idea motives are attached in the material after the piece's own motives, named `i<k> <section id>` (rhythm-only motives); `grow_find_idea_node_in` finds a section's own idea motive first and the shared `i<k>` second, so two blueprint sections each keep theirs;
3. the chords of each bar are Given in the key over that bar, then its melody, bass and inner voices (`grow_blueprint_give_melody`, `grow_blueprint_give_voices`);
4. when the section grows, its anchors and events go on its melody spans (`GrowContext.section_blueprints`, `grow_blueprint_place`).

A section with `accents` ([accents.md](accents.md)) gives the rhythm of its accents to every bar of its blueprint that gives no melody, rhythm or job (the basic idea's bars stay open when the section has a motive of its own): a note on each accent lasting to the next, so the melody starts on each accent. At seed 1 the fixture's chords-only bars compose with a melody note on every accent of every bar.

## The row

The row of a blueprint section has `blueprint` (the blueprint as realized: the given bars and the rhythms of the drawn jobs, in the request's form, as `grow_blueprint_write` writes a theme's) and `blueprint_sources` (where each bar's rhythm came from: `given`, `motif`, `restate`, `variant:<bar>`, `contrast`, `fragment:<bar>`, `liquidation:<bar>`, `cell:<K11 id>`, `open`). Sent back as the fill's `blueprint` with the same seed it composes the section again.

`test_section_blueprints` pins the fixture `blueprint-sentence.json` in section `b` of a loop (its chords, its rhythms, the anchor D5 of bar 0, the row), two blueprint sections that each keep their idea motives, an accented section with open bars, and the refusals.
