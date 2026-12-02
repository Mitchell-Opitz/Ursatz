# dimension

[Docs index](../README.md): the Ursatz docs by topic.

Path `analysis/dimension/`, tests `tests/dimension/` of the analysis tests. Depends on `model`, `theory/vocabulary` (for `ContrastAspect`), `analysis/notes` and `analysis/similarity`. Enforced by the layer table. The Composer reads it (the contrast of a theme's ideas, the critic, the harmony palette and the piece and lab rows); the intensity's own caller comes with P76 B7.

## Provides

The dimensions of music a span of notes can be measured in, and how far two spans contrast (R-709, target architecture 5.3). Every value is an exact `Rational`.

- `contrast_aspect.h` (`theory/vocabulary`): `ContrastAspect` (rhythm, contour, register, density) with `contrast_aspect_name` and `contrast_aspect_from_name`. A contrast target, whether a formal function's or a plan constraint's, names an aspect by this name.
- `dimension.h`: a `DimensionSpan` is the notes of a span in onset order (`DimensionNote`: onset from the span's start, duration, MIDI pitch), the span's length and its beat, all in whole notes. `Dimension` names the measures, held in one table in `dimension.c` (`MEASURES`, name and function), so a new dimension is a row: `register` is the mean MIDI pitch, `density` the notes per beat, `brightness` (R-730) the share of each of the degrees 2 to 7 in its raised form, from 1 (locrian) to 7 (lydian), `tension` the mean chord group rank, `dynamics` the mean level of the notes (R-843: 1 pp to 6 ff, an unmarked note counted 3, mp), `intensity` the weighted mean of the others' shares. A `DimensionNote` also has `dynamic` (0 unmarked, 1 to 6) and `percussion` (register, brightness and tension leave a percussion note out; density and dynamics count it; a span with no pitched note refuses register). `intensity` makes each of register, density, brightness, tension and dynamics a share from 0 to 1 (register (m - 36) / 48, density d / 8, brightness (b - 1) / 6, tension (t - 1) / 11, dynamics (l - 1) / 5, clamped) and takes the mean weighted by `DimensionSpan.weights` (`DIMENSION_COUNT` weights, its own not read; NULL gives `DIMENSION_INTENSITY_DEFAULT_WEIGHTS`: register, density and dynamics 1); a dimension the span refuses is left out of both sums and no dimension kept, or a weight sum of 0, is refused. A `DimensionSpan` also carries `has_center`, `center` and `material`, read only by brightness: for each degree, its raised share of the notes that sound it, or, for a degree that does not sound, 1 when the material has the raised form, 0 when it has the lowered and 1/2 with no material; pitch class 6 is the raised fourth when the natural fifth sounds or the natural fourth does not, else the lowered fifth. A span with no center is refused. `tension` (R-764) cuts the notes at every onset and release into sonorities and weights the rank 1 to 12 of each sonority of three or more pitch classes (Hindemith's chord group, [tension.md](tension.md)) by its length; a span with no such sonority is refused. `dimension_measure` gives one, `dimension_name` the name.
- `dimension_contrast` gives a `ContrastVector`, the distance of two spans in each aspect: rhythm and contour are 1 minus the similarity score of the duration ratios and of the directions between successive pitches (a uniform augmentation does not contrast; two one-note spans have contour distance 0, a one-note span against a longer one 1), register and density the absolute difference of the measures.

```c
DimensionSpan a = {notes_a, count_a, rational_ratio(1, 1), rational_ratio(1, 4)};
ContrastVector far;
dimension_contrast(&a, &b, &far); /* far.distance[CONTRAST_ASPECT_RHYTHM] is 1/2 for q. e h against q. e q */
```

An empty span, a length, beat or duration that is not positive, or a NULL argument is refused (`DIMENSION_ERR_INVALID_INPUT`, `_NULL_ARGUMENT`); an overflow or a failed allocation is its own result. Weights and a note's level are set by the caller; the piece's loop intensity and the `intensity` preferences are P76 B7. The test `dimension_measures` holds the values, `contrast_aspect` the names.
