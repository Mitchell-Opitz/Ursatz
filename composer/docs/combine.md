# Combining motives

`composer_api_combine` joins the segments of two to four motives into one motive (API 4.14, R-808). It is K10's first operation with more than one source. Back to the [docs index](README.md); the segments it cuts are those of [grow-segments.md](grow-segments.md).

## The request

| Member | Value |
|---|---|
| `meter` | required: every part is read in it (`"meter is required: every part is read in it"`) |
| `key` | the key every part is read in, default `"C major"` |
| `parts` | 2 to 4 parts (`/parts`: `"a join takes 2 to 4 parts"`) |
| `detail` | boolean, accepted for the shape of the other entries |

A part is a motive request (`input`, `harmony`, `features`, `pickup`, as the `source` of `recognize`) with two members of its own:

| Member | Value |
|---|---|
| `segment` | a label of the part's segments as its analysis gives them (its own features, else the proposal), `{"first", "last"}` (0-based note indices, inclusive), or null for the whole motive |
| `transpose` | whole number from -7 to 7, default 0: the part is moved by that many steps of its scale (the registry's tonal `transpose`) |

A part that gives `meter`, `key` or `role` is refused at `/parts/<i>/<member>`: a part is read in the request's meter and key, as a melodic motive.

## The join

Part k starts where part k-1's last note ends: no rest, no overlap. The result has part 0's key, meter, material and pickup (a later part's pickup is dropped), the notes in order, each part's chords moved to its start, the tone roles of the notes, one feature a part (`a`, `b`, `c`, `d`) and a length that ends with the last note. `motive_join` (`src/motive/motive_join.c`) does it; `motive_cut_segment` (`src/motive/motive_cut.c`) cuts a segment.

## The response

`{"motive": <the motive entry's document of the joined motive>, "parts": [{"segment", "first", "last", "transpose", "start", "notes"}], "derivation"}`. `start` is the part's onset in beats of the meter, as text (`"0"`, `"5/2"`); `segment` is the label or null; `derivation` reads `all of part 1 then b of part 2` (`notes 5 to 9 of part 2` for indices). Schemas: `schema/api/combine.request.schema.json` and `combine.response.schema.json`. Progress is one `job_step`, `combine`.

## Refusals

All are `URSATZ_ERR_REQUEST`:

| Path | Reason |
|---|---|
| `/parts` | fewer than 2 or more than 4 parts; more than 64 notes (`the joined motive has 68 notes; a motive holds 64`); more than 8 chords |
| `/parts/<i>` | a part that is not a full melodic motive (a rhythm or a contour), in another key or in another meter than part 0 |
| `/parts/<i>/segment` | an unknown label (`no segment 'z': the motive's segments are a, b`), a segment of fewer than 2 notes or one outside the motive |
| `/parts/<i>/transpose` | not a whole number from -7 to 7 |

## Example

The Knight `1:e 3:e 5:e 3:e 1:q 5:q` whole, then notes 5 to 9 of the Hornet `5:q 6:e 5:e 4:q 3:q 2:e 3:e 4:e 2:e 7,:h`, in C minor 4/4, give `1:e 3:e 5:e 3:e 1:q 5:q 2:e 3:e 4:e 2:e 7,:h`: 11 notes, two bars, features a (0 to 5) and b (6 to 10).

```json
{"meter": "4/4", "key": "C minor", "parts": [
  {"input": {"format": "degrees", "text": "1:e 3:e 5:e 3:e 1:q 5:q"}},
  {"input": {"format": "degrees", "text": "5:q 6:e 5:e 4:q 3:q 2:e 3:e 4:e 2:e 7,:h"}, "segment": {"first": 5, "last": 9}}]}
```

The workshop reaches it as `composer.combine` ([workshop docs](../../workshop/docs/README.md)).
