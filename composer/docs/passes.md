# The passes of a game loop (API 4.17, R-845)

A game loop plays its body again and again. `passes` says how each pass is played: the level it is played at, the lines that rest, the lines moved an octave. It is a member of the game loop piece request; a form with sizes refuses it at `/request/passes`: "passes play a game loop's body". A request without it composes and writes as it did.

## The member

`passes` is `{"count", "dynamics", "lines", "energy", "peak"}`. Any other member is refused at `/request/passes/<x>`.

| Member | Meaning |
|---|---|
| `count` | The passes of the body, 2 to 4 (required): `/request/passes/count` |
| `dynamics` | Optional: `count` words from pp, p, mp, mf, f, ff, one a pass (`/request/passes/dynamics`) |
| `lines` | Up to 32 rows, each `{"line", "plays", "intro", "ending", "octave"}`, all but `line` optional |
| `energy`, `peak` | Read and kept for the energy curve of a later branch: `energy` is `rise`, `hold`, `fall` or `peak`, `peak` a pass number |

A row's `line` is a line id (`melody`, `bass`, `inner-<voice>`) or one of the twelve line roles (`counter-melody`, `harmony-line`, `chords`, `pad`, `accompaniment`, `drums`, ...), which names every line of the loop with that role (`chords` and `accompaniment` also the accompaniment's voices 1 to 8). A line the loop does not have is refused at `/request/passes/lines/<i>/line`. `plays` is the passes the line plays in, distinct numbers from 1 to `count` (`[]` for none; absent: every pass). `intro` and `ending` say whether it plays there (default true). `octave` is `count` numbers, each -1, 0 or 1, the octave the line is moved by in that pass; it is refused on drums. A line no row names plays everywhere, and no dynamic is set unless `dynamics` gives one. When two rows name the same line the later one replaces the earlier.

## The performance

The Composer resolves the rows against the lines of the composed loop (its lines table, the melody and the bass) into the plan's `passes` member (`plan_passes`, [plan.md](../../library/docs/modules/plan.md)), set on the loop version. The ending version gets count 1, its row the loop's last, and the loop's intro and ending.

A plan with `passes` is rendered performed: the intro sections once, the body and turnaround sections `count` times, then the ending sections. Each performed section keeps its role, letter, cadences and keys and its own `dynamic`, else the pass's. A resting line's spans are left out of the copy, and an octave line's notes are moved by 12 semitones. Every API render of a piece plan does this: the piece's MIDI file and MusicXML, `export` and the playability check. The plan file stays the composed loop with the member, so a regenerate works on it as before.

## The markers and the response

The loop's MIDI file has `loopStart` at the first pass's first body section and `loopEnd` at the last pass's end. The response's `loop` spans the same, and gains `body_end`, the end of the last pass's last body section, in the same time as `start` and `end`.

The response has `passes` (the loop version): `count`; `intro` and `ending` (`dynamic` when set, `rests`: the line ids that rest); and `rows`, one a pass: `pass`, `start`, `end`, `text`, `length_text` (as `loop` has them), `dynamic`, `plays` and `rests` (line ids) and `octave` (`[{"line", "by"}]`).

## Example

```json
"passes": {
  "count": 3,
  "dynamics": ["mp", "mf", "f"],
  "lines": [
    {"line": "drums", "plays": [2, 3]},
    {"line": "harmony-line", "plays": [3]},
    {"line": "melody", "octave": [0, 0, 1]}
  ]
}
```

The first pass is the melody, bass and accompaniment at mp, the second adds the drums at mf, the third adds the harmony line at f with the melody an octave up. A loop of 32 bars is 96 bars in the MIDI file, with the markers at its first and last bar.
