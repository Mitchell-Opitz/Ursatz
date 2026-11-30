#include <string.h>

#include "texture/texture_internal.h"

/*
 * The accompaniment of an accented section (R-798): one bar of eighths, a `chord` step on each accent's eighth and a `rest` elsewhere, as a
 * K11 accompaniment figure the pattern path writes as an entry's. The onsets are beats of the meter from the barline.
 */
bool accent_hits_figure(const PlanMeter *meter, const Rational *accents, size_t count, PatternAccompaniment *out) {
    if (!meter || !accents || !out || count == 0 || meter->beats_per_bar <= 0 || meter->beat_unit <= 0 || 8 % meter->beat_unit != 0) {
        return false;
    }
    long long eighths_per_beat = 8 / meter->beat_unit;
    long long steps = (long long)meter->beats_per_bar * eighths_per_beat;
    if (steps < 1 || steps > PATTERN_STEP_MAX) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->compound = true; /* the figure is made for this meter, so it fits it */
    out->layer = PATTERN_LAYER_CHORDS;
    out->step_count = (size_t)steps;
    for (long long s = 0; s < steps; s++) {
        out->steps[s].kind = PATTERN_STEP_REST;
    }
    for (size_t a = 0; a < count; a++) {
        Rational at;
        if (rational_mul_int(accents[a], eighths_per_beat, &at) != RATIONAL_OK || at.den != 1 || at.num < 0 || at.num >= steps) {
            return false;
        }
        out->steps[at.num].kind = PATTERN_STEP_CHORD;
    }
    return true;
}
