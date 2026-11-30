# Connecting phrases

A connecting phrase joins two keys (R-796, R-797). It is a 4 or 8 bar section whose first half reads in the key before it and whose second half reads in its own key. This page holds the planner that writes its chords; the request member that uses it is B3 of P71.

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
