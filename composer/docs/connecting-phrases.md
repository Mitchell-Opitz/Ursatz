# Connecting phrases

A connecting phrase joins two keys (R-796, R-797). It is a 4 or 8 bar section whose first half reads in the key before it and whose second half reads in its own key. This page holds the planner that writes its chords; the request member that uses it is below.

## The planner

`connect_move_plan` (`composer/src/harmony/connect_move.h`) takes the chord types, two keys, a move, a smoothness and the bars (4 or 8) and fills a `ConnectPlan`. Its chords are four, each held for bars / 4 bars:

| Chord | Read in | What it is |
| --- | --- | --- |
| 1 | the first key | `I` |
| 2, X | the first key | a triad of the key that is not diminished, chosen by the move |
| 3, Y | the second key | its IV or II (IV or VI in minor) when smooth; its dominant seventh when abrupt |
| 4 | the second key | `V7` |

Each triad is written with `composer_chord_text_of`, so `request_read_chords` reads it back as that triad; Y abrupt and the last chord are written `V7`. A modal key on either side is refused (`a connecting phrase joins major and minor keys`).

## The moves

| Move | X and Y |
| --- | --- |
| `pivot` | X is a chord both keys hold, the one that is the second key's II, IV, VI, I, III, V, VII first (minor: IV, VI, III, I, VII, V, II); Y is that chord when smooth and it is IV or II, else the Y of least voice motion |
| `common-tone` | the pair that shares most tones, X not the same chord as Y, then the least voice motion, then the lowest X |
| `chromatic` | the pair with no tone in common, no voice moving more than two semitones and one moving a semitone onto a note the first key lacks; the least voice motion first |
| `direct` | X is the first key's V; Y is the second key's I when smooth, its `V7` when abrupt |

Voice motion is the least sum of semitone steps over the orders of Y's root, third and fifth. A move that cannot be made answers `URSATZ_ERR_UNSATISFIABLE`: `C major and F# major share no chord`, `no chord of C major shares a tone with F# major's IV or II`, `no chord of C major moves by step to F# major's IV or II`.

## Defaults

`connect_move_default` gives the first move of the relation's `reached_by` (the K6 entry, [knowledge.md](../../library/docs/modules/knowledge.md)) that plans 4 bars, else `pivot`, else `chromatic`, else `direct`. From C, the tritone relation gives `chromatic` and the dominant `pivot`.

## The reference

`phases/P71-measure/connect_move.py` in Claude Master computes the same chords; `test_connect_move` pins its rows (C major and F# major both ways with every move and smoothness, and the cases of the reference README).

## In a game loop

A section of a [piece request](piece-request.md) with `connect` is a connecting phrase (API 4.13): an intro or body section of 4 or 8 bars, a transition by its function. `connect` is `{"move": "pivot" | "common-tone" | "chromatic" | "direct", "smoothness": "smooth" | "abrupt"}`, each member optional: the move is the first of the `reached_by` of the region's relation that plans (`connect_move_default`), else `pivot`, `chromatic`, `direct`; the smoothness is smooth. The section's `region` is the key it reaches; the key before it is the region of the section before. It takes no `harmony` (its chords are its move's) and no coda function.

- The key lane changes at the section's half: the first half is in the key before, the second in the section's own key.
- Its chords are the planner's, in each half's key (`piece_connect_chords`), written into the blueprint below and Given from it; the last chord is the dominant seventh of the key it reaches and the next section opens on I there.
- A request the planner refuses is refused at `/request/sections/<i>/connect` with its message: `a connecting phrase needs a section before it`, `'t' connects C major to C major`, `C major and F# major share no chord`.
- The key check of a game loop (`piece_check_keys_in` with `loop`) does not ask the keys to be closely related to home, and counts a change into the key the seam takes as a modulation: the way home is a connecting body section.
- The plan's section records the move and smoothness used. The row has `connect` (`move`, `smoothness`, `from`, `to`, `chords`: `bar 1: I, bar 2: I, bar 3: IV, bar 4: V7`) and the function text `a connecting phrase from C major to F# major by a chromatic move, liquidating to the upbeat chord`. `ursatz show <plan> --view summary` adds `move C major->F# major chromatic smooth`.
- The vocabulary lists `connect_moves`, `connect_smoothness` and each tonal relation's `moves`.

Measured (`phases/P71-measure/make_cases.py --connect` in Claude Master, seeds 1 to 10): each of the nine cases (the tritone with the chromatic, abrupt chromatic, common-tone and abrupt direct moves, 8 bars, the dominant by pivot, the mediant by common tone, A minor to E flat minor in 3/4, and the knight shape with B in IV) composes at its own seed on 10 of 10.

## The drawn blueprint (API 4.13, R-800)

A connecting phrase is a [blueprint section](section-blueprints.md) whose blueprint the Composer writes (`piece_connect_blueprint`), over the piece's basic motive when the section has none:

- every bar's `chords` are the planner's (a bar of a blueprint fill that gives chords keeps them); the chords of the bars before the half are Given in the key before, the rest in the section's own key;
- with `accents` ([accents.md](accents.md)) each open bar's rhythm is the accents' (`x:q. x:q. x:q` for `0`, `3/2`, `3` in 4/4);
- a `common-tone` move with rhythms in the two bars around the half puts an anchor on the last onset of the first half and one on onset 0 of the second, both the common pitch class (the B of III held into IV from C to F#) in the octave nearest the middle of the melody's default range; a `chromatic` move anchors the last onset of the first half on a note of X and onset 0 of the second on its semitone neighbour in Y.

The marks are placed on the melody spans when the section grows. A bar that restates the motif exactly (the presentation's second bar of a 4-bar sentence) keeps the motif's pitch, so there the anchor holds only where melody-fill writes the bar (the note at the half, in the 4-bar case). A transition liquidates its fragments (R-504), so the idea motives of the first and second fragment (the accents' rhythm of the half bar) are not attached: those bars' melodies are the liquidated motif's.

The row's `blueprint` is the drawn one (the written chords, and the accents' rhythm in the bars after the presentation) and `blueprint_sources` says where each bar's rhythm came from; `connect` is kept. A blueprint fill on a connecting section is merged: a bar it gives keeps its rhythm, chords and anchors, and the planner fills the rest. To edit a drawn phrase, copy its row's `blueprint` back as the section's `fill`.

## The sweep (gate 2, R-807)

`test_connecting_phrase_sweep` composes the eight cases of `fixtures/piece/connect` and Michelle's tritone transition (`fixtures/piece/knight-transition.json`) on seeds 1 to 10 ([testing/connecting-phrases.md](testing/connecting-phrases.md)). In every piece that composes at its own seed each connecting phrase has its key spans split at its half, the planner's chords, V7 of the key it reaches as its last chord and I there as the next section's first. In the transition the melody, the bass and the top accompaniment voice strike 0, 3/2 and 3 of every bar of T, each note there accented in the layers and velocity 100 in the MIDI file. All nine compose at 10 of 10 seeds (the pins: 9 for each case, 10 for the transition).

