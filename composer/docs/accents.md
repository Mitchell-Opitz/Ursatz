# Accents

A section of a game loop may name the onsets its notes are accented on (API 4.13, R-798). Back to the [docs index](README.md); the request member is in [piece-request.md](piece-request.md).

## The member

`accents` on a section of a [piece request](piece-request.md): 1 to 8 onsets within a bar, in beats of the meter from the barline, ascending from 0, each a whole number or a fraction string (`["0", "3/2", "3"]`). An onset at or past the bar, or off the eighth grid, is refused at `/request/sections/<i>/accents` (`accents: 7/2 is past the bar of 3/4`, `accents: 1/3 is not on an eighth`). The member belongs to a request and a plan section; a form section and an overlay take none.

## What an accented section does

- **Chords.** Its accompaniment is the pattern `hits` in place of the request's accompaniment and voicing: a figure of one bar of eighths (8 in 4/4, 6 in 3/4 and 6/8, 4 in 2/4) with a `chord` step on each accent's eighth and a `rest` elsewhere (`accent_hits_figure`), in the default chords register, written by the pattern path as a K11 accompaniment entry's figure is. The top voice sounds a chord on every accent of every bar; a beat whose melody leaves no voicing is left unvoiced, as for any pattern.
- **Bass.** After the texture stage a bass note that sounds across an accent onset is split there into two notes of the same pitch (the second made from the first by a copy), so the bass strikes every accent too (`accent_hits_split_bass`).
- **Marks.** A note inside the section that starts on an accent is accented: `RenderedPlan.accents`, `LineNote.accent` and `PerformerNote.accent`, written as MIDI velocity 100 and a MusicXML accent ([realization.md](../../library/docs/modules/realization.md)); every other note stays at 64.
- **Row and view.** The section's row has `accents` (the onsets as given) and `ursatz show --view summary` adds `accents 0 3/2 3`.

A section without `accents` is as it was: no pattern, split or mark changes, and every file is byte for byte as before. The melody's rhythm on the accents is the blueprint's job: a section's blueprint bars take the accents' rhythm when they give none ([section-blueprints.md](section-blueprints.md)).

## Measured

`test_section_accents` composes the loop-and-ending fixture with section `a` accented `["0", "3/2", "3"]` at seed 2 (the first of seeds 1 to 16 that voices every bar's first two beats; at seed 1 one bar's are left unvoiced under the melody): every bar of `a` has a chord on each accent and none elsewhere, the bass starts a note on each, every note of `a` that starts on one is accented in the realization and written at velocity 100, and every other note is 64.
