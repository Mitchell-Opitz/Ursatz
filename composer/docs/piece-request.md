# The piece request

The JSON file `ursatz piece` reads ([cli-piece.md](../../cli/docs/cli-piece.md), R-173). It holds the structure of a looping game
track (an intro, a body, a turnaround and an ending, [the game loop](piece-structure.md)) and the brief. Schema
`ursatz-piece-request`, version 1 (the game loop) or 2 (any built-in form, [below](#a-piece-of-another-form-schema-version-2)).
Back to the [docs index](README.md).

```json
{"schema": "ursatz-piece-request", "schema_version": 1,
 "key": "D", "material": "minor", "meter": "4/4",
 "motive": null,
 "sections": [
  {"id": "intro", "part": "intro", "letter": "I", "beats": 8, "pickup": "0", "cadence": null, "fill": {"kind": "empty"}},
  {"id": "a", "part": "body", "letter": "A", "beats": 32, "pickup": "0", "cadence": null,
   "fill": {"kind": "motif", "motive": {"degrees": "1:e 3:e 5:e 3:e 1:e 3:e 5:e 1':e", "pickup": "0", "role": "melodic"},
            "forms": [], "into": "sentence", "hybrid": null}},
  {"id": "b", "part": "body", "letter": "B", "beats": 16, "pickup": "0", "cadence": null,
   "fill": {"kind": "motif", "motive": {"degrees": "5:e 4:e 3:e 2:e 4:e 3:e 2:e 1:e"}, "forms": [], "into": null, "hybrid": null}},
  {"id": "t", "part": "turnaround", "letter": "T", "beats": 8, "pickup": "0", "cadence": null, "fill": {"kind": "empty"}}],
 "accompaniment": null, "voicing": null,
 "style": "/abs/path/style.json", "style_weight": "1/2", "without": [], "tempo": null}
```

## The brief

| Member | Meaning |
| --- | --- |
| `key`, `material` | The tonic (or a key like `"D minor"`) and the material: an id, name, key word or alias of a material the Composer writes keys in (major, natural minor and the church modes: [modes.md](modes.md)), or `style`, which takes the style's most common mode and needs a `style`. The old member `mode` (`major`, `minor`, `style`) is still read (the stored `request.json` files of the GUI use it) and `material` and `mode` together are refused. |
| `meter` | `2/4`, `3/4`, `4/4` or `6/8`. A form that lists its meters ([forms.md](forms.md)) refuses another at `/request/meter`: `the Minuet form is in 3/4`. |
| `motive` | `null`, or the piece's basic motive (a degree list as in the [theme request](theme-request.md#motives), melodic). With `null` the basic motive is the own motive of the first motif section, else one invented. It may be as long as the basic idea of every theme section: 2 bars when all are 8 bars, else 1. A longer one is refused at `/motive`. |
| `keyboard` | As in the theme request ([keyboard.md](keyboard.md)), once for the piece: every plan it writes has the choices, and the response has `playability` from the first version. Refused at `/request/keyboard/...`. |
| `lines` | As in the theme request ([lines.md](lines.md)), once for the piece: written on the loop and on the ending version (per key run, not in the seam) and on each part of a sized or compound form. The response has `lines`. A regenerate of a section with layers and variations of a request with lines are refused (API 4.17, R-840). |
| `passes` | A game loop only: how the loop is played when its body repeats: `count`, `dynamics` and `lines` rows of what each line does in each pass ([passes.md](passes.md), API 4.17, R-845). The response has `passes` and `loop.body_end`. |
| `arrangement` | As in the theme request ([arrangement.md](arrangement.md)), once for the piece: every plan it writes has the `scoring`. Refused at `/request/arrangement/...`. |
| `accompaniment`, `voicing` | As in the theme request, on every section: `{"pattern": "any" or "block" or "arpeggiated" or "alberti" or "oom-pah"}`, or `"satb"` or `"chorale"`, not both. The pattern `motive` is not available in a piece. The pattern is also the id of a K11 accompaniment entry (API 4.16, R-834: `michelle.pattern.arpeggio-eight`, `schoenberg.pattern.alberti`, a user's own; an unknown id, a rhythm cell or an entry not written in the meter is refused at `/request/accompaniment`). The pattern `block` also takes `"voicing": "<id>"` ([modes](modes.md#voicings)). |
| `style`, `style_weight`, `without`, `tempo` | As in the theme request. The tempo goes into the MIDI and MusicXML files of both versions. With no `tempo` and no style tempo, a form that gives a tempo supplies it (`tempo` `{"from": "form"}` in the response). |
| `preferences` | The settings of the piece (API 4.13, R-801): the document of a theme request's `preferences` ([preferences.md](preferences.md)) with its `melody`, `development`, `harmony` and `texture` groups, which set the melody stage, the development of a theme and the chords and voicing as they do for a theme. `candidates`, `critic` and `blueprint` are theme settings and refused at `/request/preferences/<group>` (`a piece composes one candidate: candidates is a theme setting`); a bad value is refused at its path under `/request/preferences`. The response echoes it as `preferences`. A request without it is composed as it always was. |

## Sections

`sections` lists the sections in time order, grouped by part: the intro, then the body, the turnaround, the ending. At most 32.
The body is required; the others may be left out, and a request without an ending gets one of 2 empty bars closing in a PAC
(`id` `end`).

| Member | Meaning |
| --- | --- |
| `id` | A name of 1 to 15 characters, different for each section. |
| `part` | `intro`, `body`, `turnaround` or `ending`. `role` is the same member under the name the section description gives it (R-605): give `role` or `part`, not both (refused at `/request/sections/<i>`). |
| `letter` | The form letter shown in the MIDI marker; the id's first letter, capitalized, when left out. |
| `beats` | The length: a whole number of beats of the meter, 1 or more; or `bars`, a whole number of bars. |
| `region` | The key the section is in, or the key a connecting phrase reaches (R-610): `"home"` (the request's key, as without it), `{"tonic": "Eb", "material": "major"}`, or `{"relation": "dominant", "anchor": "home"}` where the relation is a [vocabulary](api/vocabulary-and-validation.md) `relations` id, name or alias and the anchor is `home`, `previous` (the section before) or the `id` of an earlier section. A region is in any material the Composer writes, on any tonic: major, natural minor or a church mode (`{"tonic": "C", "material": "locrian"}`, `"two steps brighter"` of an anchor: [modes.md](modes.md#mode-shifts-in-pieces)); another material (the harmonic minor) is refused at `/request/sections/<i>/region` ("section 'a' is in C harmonic minor: the Composer writes major, minor and modal keys"). A theme given to a section must be in the section's material, or the section is refused at its `fill` ("the theme is in C natural minor, the section in C locrian"). A section row of the response carries its `brightness`. A section that starts in another key than the one before cannot open with a presentation (a key opens on a phrase model): give it `"into": "period"`, and the section that returns home too. The seam takes the first body section's key. |
| `pickup` | Beats of anacrusis before the section, as a string or number (`"0"`, `"1"`, `"1/2"`); shorter than a bar. It is not part of `beats`. |
| `cadence` | `null` for the default (an HC for the last section of the intro and of the loop, a PAC for the last of the ending, an IAC for the others), or `PAC`, `IAC`, `HC`, `DC` or `PC`. |
| `function` | Optional, `null` or left out for none (API 1.23, R-508, R-510): `"transition"` (a body section but not the turnaround or the ending: a theme section of 4 or 8 whole bars with a half cadence, grown as the main theme's liquidating transition) or `"coda"` (the ending: 8 whole bars, a perfect authentic cadence, three phrases of 4, 2 and 2 bars). Any other value is refused at `/request/sections/<i>/function` (`the function must be transition or coda, not '<value>'`); a transition or coda the structure does not allow is the bad-request failure ([form-parts.md](form-parts.md#the-game-loop)). The vocabulary's `piece_functions` lists the values and the parts each can be in. The rows of the result name it. |
| `connect` | A connecting phrase (API 4.13, R-797): `{"move": "pivot" | "common-tone" | "chromatic" | "direct", "smoothness": "smooth" | "abrupt"}`, each member optional; an intro or body section of 4 or 8 bars with no `harmony`, a transition by function. Its `region` is the key it reaches: it changes key at its half on its move's chords, from the key of the section before. Refused at `/request/sections/<i>/connect` when it cannot be planned. [connecting-phrases.md](connecting-phrases.md). |
| `accents` | The onsets within a bar its notes are accented on (API 4.13, R-798): 1 to 8, in beats from the barline, ascending from 0, whole numbers or fraction strings (`["0", "3/2", "3"]`). Its accompaniment is a chord on each accent, its bass strikes them, and the notes that start on them are written louder and accented ([accents.md](accents.md)). Refused at `/request/sections/<i>/accents` past the bar or off the eighth grid. |
| `dynamic` | `pp`, `p`, `mp`, `mf`, `f` or `ff` (API 4.17, R-844): the level the section's notes are played at. The MIDI file's velocities are 33, 49, 64, 80, 96 and 112 (64 for a section with none; an accented note 36 more, at most 127) and the MusicXML has a dynamics direction at the section's start. A game loop section and an overlay of a form with sizes take it; the section rows of the response carry it. Refused at `/request/sections/<i>/dynamic` for any other word. |
| `accompaniment` | `null`, or `{"pattern": <a name or a K11 accompaniment entry id>}` (API 4.16, R-834): the accompaniment this section is written in, in place of the piece's. Refused at `/request/sections/<i>/accompaniment`: the pattern `motive` ("a section's accompaniment cannot be a motif"), a section with `accents` ("an accented section is written in hits"), a piece with a `voicing` ("the piece's voicing writes the inner voices"), an unknown id. |
| `preferences` | The settings of this section alone (API 4.13, R-801): the `melody` and `development` groups, applied over the piece's for the notes and ideas written in this section. Any other group is refused at `/request/sections/<i>/preferences/<group>` (`a section takes melody and development settings; give harmony to the piece`). Its row of the response carries the two groups as they apply. A section's settings reach the sections after it only through the notes before them. |
| `harmony` | The section's harmony, given before it is composed (R-610; the harmony stage fills what is left): `{"progression": "i iv V i", "cells": 2}` (Roman numerals, `cells` harmony cells each, a bar when left out or 0), `{"schema": "prinner"}` (a galant schema from the vocabulary's `schemas`, one stage a cell from the section's first bar, derived in the section's key; refused for a section that changes key) or `{"chords": [{"bar": 2, "text": "V@3/2"}]}` (bars count from 1; the text is the theme request's own-harmony syntax, one or two chords a bar). Refused at `/request/sections/<i>/harmony`: with a theme fill ("a theme brings its harmony"), on a section that returns another or a liquidation, retransition or coda, a progression longer than the section, a numeral or chord that cannot be read, and a result the plan refuses (the reason is in the message). |
| `fill` | What fills the section: see below. `null` or left out is `{"kind": "empty"}`. |

A section is read through the section description of the plan library ([plan module](../../library/docs/modules/plan.md)): the members above, `null` for a member left out, and an error that names the member at its path (`/request/sections/<i>/cadence`) with the codec's message. A motif section whose motive is not the piece's basic motive (the first motif section's, else `motive`) has a motive of its own, a node `own <id>` in the material that the section's motive reference names (R-610); before P60 a later section's motive was dropped.

A section of whole bars needs room for its cadence and a last chord of a whole bar: 2 bars at least. A section of one bar
cannot be composed (the structure stage leaves it open). Sections that do not start or end on a barline, or are shorter than
a bar, are composed as free phrases ([piece-structure.md](piece-structure.md)). Any section that is not the loop's end can be
of any length that composes; a sentence at the loop's end (nothing after it but the seam) is the hardest to compose.

A free phrase with a motive of its own (R-811) is made from it, not from the piece's basic motive: a section of a game loop that is composed as a free phrase and whose `fill` is a `motif` or `blueprint` with a `motive` that is not the basic motive starts its melody from that motive (its first notes are the motive's); every other free phrase keeps the basic motive. The motive of a section is the motif a person assigns to it in the workshop (`section.set motive`, [workshop commands](../../workshop/docs/commands.md)).

### Fills

| `kind` | Members | Meaning |
| --- | --- | --- |
| `empty` | | Nothing of its own: made from the piece's basic motive. |
| `motif` | `motive`, `forms`, `into`, `hybrid`, `construction` | A motive of its own (`null`: the basic motive), saved forms of it for the motives stage (as in the theme request, at most 64 in the request), and for a section of 4 or 8 whole bars the theme it is built into: `into` `sentence` (default), `period` or `hybrid` (with `hybrid` as `--hybrid` writes it). With a `construction` (`"auto"`, or `{"ideas": {...}, "extensions": [...]}` as the [theme request](theme-request.md) gives it) the section is a theme of its whole bars, 3 to 16, with no pickup, built with that construction, whatever its length; a construction on a section of other bars or with a pickup is refused at `/sections/<i>/fill/construction`. Without one any other length is a free phrase. |
| `theme` | `plan` | A plan the `theme` or `grow` command wrote: its realized lanes are Given to the section, moved and transposed to it. The theme must be as long as the section, in the same meter and mode. In the request file of the `piece` command `plan` is the path of the plan file; in a request to the [API](api/theme-and-piece.md#composer_api_piececontext-request_json-job-out) it is the plan object itself, with an optional `source` (the name shown as the section's source), and a path is refused. The command reads the file into the request. |
| `blueprint` | `blueprint`, `motive`, `into`, `hybrid`, `construction` | The section is a theme of 3 to 16 bars written as a blueprint (API 4.13, R-799): its chords, rhythms, anchors and events bar by bar, as a theme request's `blueprint` without its climax; no `harmony`. [section-blueprints.md](section-blueprints.md). |
| `progression` | `numerals`, `cells` | The old form of `harmony.progression`, read as it with an empty fill (give `harmony` or this fill, not both): Roman numerals separated by spaces (`"i iv V i"`), `cells` harmony cells each (a bar when left out; a cell is half a bar in 4/4). The harmony stage fills the rest of the section. |

## A piece of another form (schema version 2)

`"schema_version": 2` names a built-in form in `form` (`binary`, `rounded-binary`, `ternary`, `variations`, `loop`,
`layered` or `game-loop`; [the API serves them](api/vocabulary-and-validation.md#forms-composer_api_formsout)). Version 1 is
the game loop and refuses a `form` at `/request/form`; a version 2 request without `form`, or with another name, is refused
there too, with the built-in names. The brief (`key`, `material`, `meter`, `motive`, `accompaniment`, `style`, `style_weight`,
`without`, `tempo`) is as above. The rest depends on the form:

| Form | Members |
| --- | --- |
| `game-loop` | `sections` and `voicing` as above. `bars`, `count` and `modulate` are refused at their paths. A version 2 game loop request answers as the version 1 request does. |
| a form with sizes | `bars` (0 to 512) and `count` (0 to 64) pick the size (none: the form's default; a size the form has no such of is refused at `/request/bars`, or `/request/count` when only `count` was given, with the sizes it has); `modulate` plans the keys of the sections from the seed. `sections` lists overlays on the size's sections (below); `voicing` is refused at its path. |

A form with sizes has the one version `piece`, no loop and no ending (`loop` is `null`, and `ending_musicxml` is refused). Its
sections are those of its size, with the roles, returns and motives the [form document](forms.md) gives. `sections` there lists
overlays (R-610): each names a section of the size in `name` (refused at `/request/sections/<i>/name` when the size has none, or when
it is named twice) and gives it a `region` (as above, `previous` being the section before in the size), a `motif` fill with a `motive`
of its own, an `accompaniment` of its own (as above, the same member), a `harmony` (as above) or a `theme` fill (`plan`, in the same material as the section's key: its pairing and cadences become the section's, its
lanes are moved and transposed to it). `into`, `construction` and `forms` are refused, the form gives the shape; a fill, a harmony or an accompaniment on a section that
returns another is refused ("'A return' returns 'A': give it to 'A'") and on a liquidation, retransition or coda ("a coda is grown by its
operator"). The keys the form draws for the other sections are as before, and a request with regions plans the cadences across the sections
as a modulating piece does. The motive of the piece, when given, is the basic motive. Each seed that gets stuck is passed over and the next is
tried (up to 16), with the plan built again for each, so a modulating piece plans its keys again.

## Errors

The `piece` command and the [composer API](api/theme-and-piece.md#composer_api_piececontext-request_json-job-out) read the request the same way: the command
reads the file (and the plan file of each theme fill) into the API request, and a member that is not valid is refused with its
path in the request (`/request/sections/<i>/cadence`) in the API and as a message and exit 1 in the command. The saved forms
and motives of a motif fill are inline in both.

A request that does not read is exit 1: not JSON, another schema, no body, parts out of order, a repeated id, a bad pickup, a
cadence that is none of the five, an unknown fill kind, degrees that do not read, a theme plan that cannot be read or does not
fit, a progression that cannot be read or runs past its section.
