# Transformation presets

A transformation preset (K14, kind `preset`, subtype `transformation`; R-809) is what a motif's variant is made for: a "boss version", a "sad version". A theme request names one in `transform`, by id or inline, and the Composer rewrites the request by it before it reads it (API 4.14). Back to the [docs index](README.md); the style presets of the Composer are in [presets.md](presets.md).

## The content

Every member is optional (`knowledge/json-schema/preset.transformation.schema.json`):

| Member | Value |
|---|---|
| `operations` | 0 to 4 steps `{op, params}` of the [variant registry](variant-registry.md), applied in order to every motive the request gives a slot or an idea (not the accompaniment motive), at the run's seed |
| `mode` | the material the theme is composed in (`minor`, `phrygian`, a K1 id): a material a key takes ([modes.md](modes.md)) |
| `tempo` | whole quarter notes a minute, 20 to 400 |
| `register` | whole octaves from -2 to 2: every note of the motives and the melody's range move by them |
| `preferences` | a [preferences](preferences.md) document, merged over the request's member by member |
| `accompaniment` | `{"pattern", "voicing"}`, read as the theme's `accompaniment` is |

`transform` is a string (the id of a K14 entry, refused at `/transform` as `'<x>' is not a transformation preset` when it is not one), an object (the content) or null (none: the request composes as it did). A member that does not read is refused at `/transform/<member>`; a step at `/transform/operations/<i>`; a bad preference at `/transform/preferences/...`.

## The rewrite

`api_theme_transform` rewrites the request in place, in this order, and every other member stays:

1. `material` is the preset's `mode` (a `mode` member goes).
2. `tempo` is the preset's.
3. `preferences`: a group or key the preset gives replaces the request's.
4. The melody's range (`preferences.melody.range`, read with the request's preset and preferences) moves by 12 semitones a register octave; a range outside MIDI 36 to 108 is refused at `/transform/register`.
5. `accompaniment` is the preset's (`blueprint.accompaniment` when the request has a blueprint; a blueprint with inner voices refuses it at `/transform/accompaniment`).

Then each slot and idea motive goes through the operations and the register. An operation a motive refuses is `/transform/operations`: `<preset> refuses motive '<id>': <reason>`.

## Church modes

A mode outside major and minor composes by the balanced development, as such a key does without a preset (the blueprint generator writes major and natural minor only, R-756): the response's `brief.development` says `balanced` and the preset's `blueprint` preferences have no effect. Measured on the prototype's `boss` (phrygian) and `frustrated` (dorian).

## The echo

The response has `transform` after `preferences`: `{"id" (null for an inline one), "motives": [{"id", "chain", "derivation"}] (the steps as applied to each motive), "material", "tempo", "register", "accompaniment"}`; members the preset did not set are null (register 0). The `validate` kind `preset` checks a content, with paths relative to it (`/register`), and answers `{"request": <the content>}`.

## Example

```json
{"mode": "minor", "tempo": 66, "register": -1,
 "operations": [{"op": "augment", "params": {"ratio": "2:1"}}],
 "preferences": {"blueprint": {"sounds": {"appoggiatura": 6, "long_weak": 6}}},
 "accompaniment": {"pattern": "michelle.pattern.arpeggio-wave"}}
```

The Knight as an 8-bar sentence in C minor at seed 1 with it: tempo 66, the motive augmented, the range 48 to 72, the arpeggio wave. The workshop checks and stores presets ([workshop docs](../../workshop/docs/README.md)).
