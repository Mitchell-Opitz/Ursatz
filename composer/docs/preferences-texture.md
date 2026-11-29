# The texture group of the preferences (P73 B9, R-793)

The `texture` group holds the settings of the texture stage, the voicing of the inner parts ([accompaniment.md](accompaniment.md), `voicing.h`). It has one member today. Back to [preferences.md](preferences.md).

| Setting | Default | Limits | Meaning |
|---|---|---|---|
| `waive` | `[]` | a list of `parallel-fifths`, `parallel-octaves`, `direct-perfects`, `seventh-resolves`, `leading-tone-resolves`, no repeats | The checks of the voicing stage that are not held. Off by default. |

A waived check is not made: the search joins chords it would have refused, and the checker does not refuse a connection for it ([the voicing operator](accompaniment.md)). The five words are the K13 constraints `omt.rule.voicing-parallel-fifths`, `-parallel-octaves`, `-direct-perfects`, `-seventh-resolves` and `-leading-tone-resolves` (`knowledge/rule/omt.json`: stage `texture`, `waivable`, setting `texture.waive`), each with its code without `voicing-`:

- `parallel-fifths` and `parallel-octaves`: parallel fifths or octaves between any two of the four voices (the written melody against the written bass is not the voicing's to mend and is never checked).
- `direct-perfects`: direct fifths or octaves between the outer voices, asked only when the voicing writes the soprano.
- `seventh-resolves` and `leading-tone-resolves`: a chordal seventh or the leading tone of a V left unresolved in one of the voices the voicing writes.

The value reaches the voicing operator through the theme request's preferences (`ComposeConfig.voicing_waive`, `VoicingParams.waive`); a plan composed with nothing waived is byte for byte what it was. A name that is none of the five is refused at `/texture/waive/<i>` ("is not a check the texture stage can waive: " and the names), a repeat at the same place, a value that is no list at `/texture/waive`, another member at `/texture/<name>`. The setting is `texture.waive` in `composer_preferences_keys` (hard) and its five rows are in `composer_preferences_rules` (`voicing-parallel-fifths` and the others, key `texture.waive`), so `ursatz settings` overrides can waive them by name.
