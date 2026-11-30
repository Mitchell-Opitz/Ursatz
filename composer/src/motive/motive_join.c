#include <string.h>

#include <ursatz_composer/motive.h>
#include <ursatz_composer/variant_registry.h>

static const char *const kResultNames[] = {"ok",      "null",  "parts",     "form",  "key",
                                           "segment", "transpose", "notes", "chords", "time"};

const char *motive_join_result_name(MotiveJoinResult result) {
    if ((int)result < 0 || (size_t)result >= sizeof kResultNames / sizeof kResultNames[0]) {
        return "unknown";
    }
    /* "null" is not a name a caller sees: a NULL argument is a programming error, read as "parts". */
    return result == MOTIVE_JOIN_ERR_NULL ? "parts" : kResultNames[result];
}

static bool note_end(const MotiveSketchNote *note, Rational *out) {
    return rational_add(note->onset, note->duration, out) == RATIONAL_OK;
}

/* One part's notes as a motive from time 0: its segment, then its transposition. */
static MotiveJoinResult read_part(const MotiveJoinPart *part, Motive *out) {
    if (part->has_segment) {
        if (!motive_cut_segment(part->motive, &part->segment, out)) {
            return MOTIVE_JOIN_ERR_SEGMENT;
        }
    } else {
        *out = *part->motive;
    }
    if (part->transpose != 0) {
        VariantChain chain;
        memset(&chain, 0, sizeof chain);
        chain.step_count = 1;
        if (!variant_step_init(&chain.steps[0], "transpose") ||
            !variant_step_set(&chain.steps[0], "tonal", 1, 0) ||
            !variant_step_set(&chain.steps[0], "by", part->transpose, 0)) {
            return MOTIVE_JOIN_ERR_TRANSPOSE;
        }
        Motive moved;
        if (variant_apply_chain(out, &chain, 0, &moved, NULL) != VARIANT_OK) {
            return MOTIVE_JOIN_ERR_TRANSPOSE;
        }
        *out = moved;
    }
    return MOTIVE_JOIN_OK;
}

static MotiveJoinResult check_part(const Motive *first, const Motive *motive) {
    if (motive->form != MOTIVE_SKETCH_FORM_FULL || motive->accompaniment) {
        return MOTIVE_JOIN_ERR_FORM;
    }
    if (motive->has_scale != first->has_scale ||
        (first->has_scale && (motive->tonic_pc != first->tonic_pc || motive->material != first->material))) {
        return MOTIVE_JOIN_ERR_KEY;
    }
    if (rational_cmp(motive->bar, first->bar) != 0 || rational_cmp(motive->beat, first->beat) != 0) {
        return MOTIVE_JOIN_ERR_TIME;
    }
    return MOTIVE_JOIN_OK;
}

MotiveJoinResult motive_join(const MotiveJoinPart *parts, size_t count, Motive *out, size_t *failed_part) {
    if (failed_part) {
        *failed_part = 0;
    }
    if (!parts || !out) {
        return MOTIVE_JOIN_ERR_NULL;
    }
    if (count < 2 || count > MOTIVE_JOIN_PARTS_MAX) {
        return MOTIVE_JOIN_ERR_PARTS;
    }
    for (size_t k = 0; k < count; k++) {
        if (!parts[k].motive) {
            return MOTIVE_JOIN_ERR_NULL;
        }
        MotiveJoinResult result = check_part(parts[0].motive, parts[k].motive);
        if (result == MOTIVE_JOIN_OK && (parts[k].transpose < -7 || parts[k].transpose > 7)) {
            result = MOTIVE_JOIN_ERR_TRANSPOSE;
        }
        if (result != MOTIVE_JOIN_OK) {
            if (failed_part) {
                *failed_part = k;
            }
            return result;
        }
    }

    Motive joined;
    memset(&joined, 0, sizeof joined);
    Rational start = {0, 1};
    for (size_t k = 0; k < count; k++) {
        Motive part;
        MotiveJoinResult result = read_part(&parts[k], &part);
        if (result != MOTIVE_JOIN_OK) {
            if (failed_part) {
                *failed_part = k;
            }
            return result;
        }
        if (k == 0) {
            joined = part;
            joined.note_count = 0;
            joined.chord_count = 0;
            joined.feature_count = 0;
            joined.tone_override_count = 0;
            joined.form = MOTIVE_SKETCH_FORM_FULL;
        }
        if (part.note_count == 0) {
            if (failed_part) {
                *failed_part = k;
            }
            return MOTIVE_JOIN_ERR_SEGMENT;
        }
        /* A later part is read from its first note: nothing before it comes along. */
        Rational origin = k == 0 ? (Rational){0, 1} : part.notes[0].onset;
        size_t note_base = joined.note_count;
        if (note_base + part.note_count > MOTIVE_MAX_NOTES) {
            if (failed_part) {
                *failed_part = 0;
            }
            return MOTIVE_JOIN_ERR_NOTES;
        }
        Rational end = start;
        for (size_t i = 0; i < part.note_count; i++) {
            MotiveSketchNote note = part.notes[i];
            Rational relative;
            if (rational_sub(note.onset, origin, &relative) != RATIONAL_OK ||
                rational_add(relative, start, &note.onset) != RATIONAL_OK || !note_end(&note, &end)) {
                return MOTIVE_JOIN_ERR_TIME;
            }
            joined.notes[note_base + i] = note;
        }
        joined.note_count = note_base + part.note_count;
        if (joined.chord_count + part.chord_count > MOTIVE_MAX_CHORDS) {
            if (failed_part) {
                *failed_part = 0;
            }
            return MOTIVE_JOIN_ERR_CHORDS;
        }
        for (size_t c = 0; c < part.chord_count; c++) {
            MotiveSketchChord chord = part.chords[c];
            Rational relative;
            if (rational_cmp(chord.onset, origin) <= 0) {
                relative = (Rational){0, 1};
            } else if (rational_sub(chord.onset, origin, &relative) != RATIONAL_OK) {
                return MOTIVE_JOIN_ERR_TIME;
            }
            if (rational_add(relative, start, &chord.onset) != RATIONAL_OK) {
                return MOTIVE_JOIN_ERR_TIME;
            }
            joined.chords[joined.chord_count++] = chord;
        }
        for (size_t t = 0; t < part.tone_override_count; t++) {
            MotiveToneOverride override = part.tone_overrides[t];
            override.note += note_base;
            joined.tone_overrides[joined.tone_override_count++] = override;
        }
        MotiveSketchFeature *feature = &joined.features[joined.feature_count++];
        memset(feature, 0, sizeof *feature);
        feature->label[0] = (char)('a' + k);
        feature->first = note_base;
        feature->last = joined.note_count - 1;
        start = end;
    }
    joined.length = start;
    *out = joined;
    return MOTIVE_JOIN_OK;
}
