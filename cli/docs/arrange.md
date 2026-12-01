# arrange and render --parts

The `arrange` command and the `--parts` flag of `render` (R-824, R-658). Back to the [docs index](README.md).

```sh
ursatz arrange <plan.json | item:<id>> (--ensemble <id> | --arrangement <file>) [--midi <file>] [--musicxml <file>] [--tempo <bpm>] [--out <plan.json>] [--no-wait]
ursatz render <plan.json | item:<id>[@v<n>]> [--midi <file>] [--musicxml <file>] --parts
```

`arrange` gives the lines of the music to performer parts: the melody, the bass, the inner voices and the lines `ursatz theme` writes ([lines](../../composer/docs/lines.md)). The arrangement is an ensemble (`--ensemble general-midi.instrument.horn-band`, a K12 id) or a JSON file (`--arrangement`) holding the `arrangement` member of the Composer request: an `ensemble` or `parts`, and `assign`. Exactly one of the two flags is needed (exit 2 otherwise). The rules are in [arrangement.md](../../composer/docs/arrangement.md).

With a plan file, `arrange` writes the files named: `--midi` and `--musicxml` hold a track and a `<part>` for each performer (its General MIDI program, a drum kit on channel 10), `--out` holds the arranged plan with its `scoring`. It prints the parts, one a line (`<id>  <name>  <instrument>  program <n>`). A part no line goes to is not made.

With an item address (a data folder), `arrange` writes the next version with the arrangement (the command `lines.arrange`) and composes it again at the seed of the old one, so the melody stays; it prints `item <id> version <n>`. `--no-wait` prints the job's id. `--midi`, `--musicxml` and `--out` are for a plan file: `render` writes the files of an item.

`render --hands` and `--pedal` choose the hands and the sustain pedal of a piano part ([keyboard](../../composer/docs/keyboard.md)) and print its playability findings.

`render --parts` writes each part of an arranged plan to files of its own beside the files named: `piece.mid` gives `piece.trumpets.mid`, `piece.bass.mid` and `piece.piano.mid`, and `piece.musicxml` the same. Each holds the conductor track and that part alone. A plan with no arrangement has the one part `piano`, and a drum line gives `drums`.

Exit status: 0 success; 1 usage or a refusal of the request (`no ensemble 'x'` at `/arrangement/ensemble`, a line with no part); 2 both or neither flag, or any other failure; 3 an output file could not be written.

```sh
ursatz theme request.json --seed 1 --out plan.json
ursatz arrange plan.json --ensemble general-midi.instrument.horn-band --midi band.mid --out arranged.json
ursatz render arranged.json --midi band.mid --parts
```
