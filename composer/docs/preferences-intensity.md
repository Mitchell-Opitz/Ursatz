# The intensity group of the preferences (P76 B7, R-846)

The `intensity` group holds the weights of the intensity measure that reports each pass of a game loop ([passes.md](passes.md#the-intensity)). Back to [preferences.md](preferences.md).

| Setting | Default | Limits | Meaning |
|---|---|---|---|
| `weights.register` | 1 | 0 to 20 | The weight of the register of the notes |
| `weights.density` | 1 | 0 to 20 | The weight of how many notes sound |
| `weights.brightness` | 0 | 0 to 20 | The weight of the brightness of the sounds |
| `weights.tension` | 0 | 0 to 20 | The weight of the harmonic tension |
| `weights.dynamics` | 1 | 0 to 20 | The weight of the level the notes are played at |

The weights are whole numbers; a name that is none of the five is refused at `/intensity/weights/<name>`, another member at `/intensity/<name>`, a weight outside 0 to 20 at its own place. With all five at 0 the intensities of a response are null and `holds` is false. The settings are `intensity.weights.<name>` in `composer_preferences_keys` (soft), after `texture.waive`, and the group is written last in the document. A request that does not change them gets the defaults, and the passes it plays are the same whatever the weights are: they change only the report.
