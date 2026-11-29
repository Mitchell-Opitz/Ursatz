# extract command

`ursatz extract <input> --part <n> [--staff <n>] --bars <first>-<last> --name <name> [--layer <layer>] [--keep]` reads the accompaniment figure of one part of a MIDI or MusicXML file in a range of bars and prints it as a K11 accompaniment entry, `user.pattern.<name>` (R-793). The steps name chord roles, so the Composer writes the figure over any chord ([accompaniment.md](../../composer/docs/accompaniment.md#patterns-as-knowledge)); how the figure is read is in the [Analyzer's extract.md](../../analyzer/docs/extract.md). Back to the [docs index](README.md).

## Options

| Option | Meaning |
|---|---|
| `<input>` | A MIDI or MusicXML file. |
| `--part <n>` | The stream to read, from 0 (a MIDI track and channel, a MusicXML part). Required. |
| `--staff <n>` | The staff of the part, as the file numbers them from 1; default every staff. |
| `--bars <first>-<last>` | The bars to read, from bar 1 (`2-5`). Required. |
| `--name <name>` | Lowercase letters, digits and hyphens; the entry's id is `user.pattern.<name>`. Required. |
| `--layer <bass\|chords\|arpeggio\|pad>` | The register the pattern writes in; default `bass` for a low part, `arpeggio` on an eighth grid, else `chords`. |
| `--keep` | Also adds the entry to the data folder (`ursatz --data <dir> extract ... --keep`), through the command `knowledge.add`, as `ursatz apply` sends commands; the entry is then found by `ursatz knowledge show user.pattern.<name>`. An id the knowledge already has is refused (exit 1). |

The entry goes to standard output as JSON; with `--keep` a line `kept user.pattern.<name>` follows it. Rows are written for 2/4, 3/4, 4/4 and 6/8 (12/8 as two 6/8 halves).

## Exit status

0 success; 1 usage, an input that cannot be read, bars or a part the file does not have, a meter the rows do not cover, an id the knowledge already has; 2 the data folder cannot be opened (`--keep`) or any other failure.

```bash
ursatz extract nocturne.musicxml --part 0 --staff 1 --bars 2-5 --name field-left-hand
ursatz --data ~/ursatz-data extract bass.mid --part 1 --bars 1-4 --name mega-bass --layer bass --keep
```
