#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <model/pitch/midi_pitch.h>
#include <ursatz_composer/counterpoint.h>
#include <ursatz_composer/fill_rng.h>

#include "lines/lines_internal.h"
#include "util/position.h"

/*
 * The counter-melody (R-821): a line of its own rhythm against each non-material section's melody, written by a beam search (64 kept) in the
 * free counterpoint of the section's key. The rhythm: in the section's last bar one note to the end; a beat where the melody has two or more
 * onsets, or one off the beat, one note; any other beat a note on each half (each third in a compound meter). The pitches: a rest costs 4; a
 * pitch is in the key's material, in the register (below 50 to 72, above 64 to 86), on its side of the melody and above the bass sounding then;
 * on a beat a chord tone making a third or sixth with the melody (fifth +1, octave +2, anything else refused); off the beat a chord tone, or a
 * non-chord tone approached by step (+1) and left by step; a second or seventh with the melody +1; leaps 0 semitones +2, 1 to 2 +0, 3 to 4 +0.5, 5 to 7
 * +1.5, 8 to 12 +3, larger refused; a leap of 5 or more not followed by a step back +1; parallel fifths or octaves with the melody or the bass refused;
 * ties broken by the rng. A rest is always possible, so the search never fails.
 */

#define NONE INT_MIN
#define REST (-1)
#define BEAM 64
#define ONSETS_MAX 1024

typedef struct {
    double cost;
    int pitch; /* REST for a rest */
    int parent;
} BeamNode;

typedef struct {
    Rational at;
    Rational duration;
} Onset;

static int mod12(int value) {
    return pitch_class_of_midi(value);
}

static bool perfect(int a, int b) {
    int interval = mod12(a - b);
    return interval == 0 || interval == 7;
}

static bool parallel(int prev_a, int prev_b, int a, int b) {
    if (prev_a == NONE || prev_b == NONE || a == NONE || b == NONE || prev_a == a) {
        return false;
    }
    return perfect(prev_a, prev_b) && perfect(a, b) && mod12(prev_a - prev_b) == mod12(a - b);
}

static bool in_pcs(const int *pcs, size_t count, int midi) {
    for (size_t i = 0; i < count; i++) {
        if (pcs[i] == mod12(midi)) {
            return true;
        }
    }
    return false;
}

static int compare_nodes(const void *left, const void *right) {
    const BeamNode *a = (const BeamNode *)left;
    const BeamNode *b = (const BeamNode *)right;
    return a->cost < b->cost ? -1 : (a->cost > b->cost ? 1 : 0);
}

/* The rhythm of the counter-melody over a section's melody notes [first, first + count): onsets and lengths. */
static size_t rhythm(const LinesContext *context, size_t first, size_t count, Onset *out) {
    Rational start = context->melody[first].onset;
    Rational end = POSITION_ZERO;
    for (size_t i = first; i < first + count; i++) {
        Rational stop = position_add(context->melody[i].onset, context->melody[i].duration);
        if (rational_cmp(stop, end) > 0) {
            end = stop;
        }
    }
    Rational t = position_sub(start, position_remainder(start, context->beat));
    Rational half = position_div(context->beat, context->compound ? 3 : 2);
    Rational last_bar = position_sub(end, context->bar);
    size_t n = 0;
    while (rational_cmp(t, end) < 0 && n < ONSETS_MAX - 4) {
        Rational beat_end = position_add(t, context->beat);
        size_t on_beat = 0;
        bool first_on_start = false;
        for (size_t i = first; i < first + count; i++) {
            const Rational *onset = &context->melody[i].onset;
            if (rational_cmp(*onset, t) >= 0 && rational_cmp(*onset, beat_end) < 0) {
                if (on_beat == 0) {
                    first_on_start = rational_cmp(*onset, t) == 0;
                }
                on_beat++;
            }
        }
        if (rational_cmp(t, last_bar) >= 0) {
            out[n++] = (Onset){t, position_sub(end, t)};
            break;
        }
        if (on_beat >= 2 || (on_beat == 1 && !first_on_start)) {
            out[n++] = (Onset){t, context->beat};
        } else {
            for (Rational u = t; rational_cmp(u, beat_end) < 0 && n < ONSETS_MAX - 4; u = position_add(u, half)) {
                out[n++] = (Onset){u, half};
            }
        }
        t = beat_end;
    }
    return n;
}

/* One section: the beam search over its onsets; the notes it chose go into written (counting up). */
static PlanResult write_section(const LinesContext *context, size_t first, size_t count, LinesSide side, FillRng *rng, LinesWritten *written,
                                size_t *written_count, LinesCounterReport *report) {
    Onset *onsets = (Onset *)malloc(ONSETS_MAX * sizeof(Onset));
    BeamNode (*layers)[BEAM] = (BeamNode(*)[BEAM])malloc(ONSETS_MAX * sizeof(*layers));
    size_t *sizes = (size_t *)malloc(ONSETS_MAX * sizeof(size_t));
    BeamNode *children = (BeamNode *)malloc(BEAM * 64 * sizeof(BeamNode));
    if (onsets == NULL || layers == NULL || sizes == NULL || children == NULL) {
        free(onsets);
        free(layers);
        free(sizes);
        free(children);
        return PLAN_ERR_ALLOC;
    }
    const size_t n = rhythm(context, first, count, onsets);
    const bool below = side == LINES_BELOW;
    const int low = below ? 50 : 64;
    const int high = below ? 72 : 86;
    const LinesNote *melody = &context->melody[first];
    for (size_t i = 0; i < n; i++) {
        int mp = NONE, b = NONE;
        lines_sounding(melody, count, onsets[i].at, &mp);
        lines_sounding(context->bass, context->bass_count, onsets[i].at, &b);
        const int *pcs;
        size_t pc_count = lines_chord_at(context, onsets[i].at, &pcs);
        unsigned scale = lines_scale_at(context, onsets[i].at);
        bool strong = lines_strong(context, onsets[i].at) || position_remainder(onsets[i].at, context->beat).num == 0;
        int pm = NONE, pb = NONE;
        const int *prev_pcs = NULL;
        size_t prev_pc_count = 0;
        if (i > 0) {
            lines_sounding(melody, count, onsets[i - 1].at, &pm);
            lines_sounding(context->bass, context->bass_count, onsets[i - 1].at, &pb);
            prev_pc_count = lines_chord_at(context, onsets[i - 1].at, &prev_pcs);
        }
        size_t parents = i == 0 ? 1 : sizes[i - 1];
        size_t made = 0;
        for (size_t s = 0; s < parents; s++) {
            const BeamNode *state = i == 0 ? NULL : &layers[i - 1][s];
            double base = state ? state->cost : 0.0;
            children[made++] = (BeamNode){base + 4 + (double)fill_rng_below(rng, 1000) * 1e-6, REST, (int)s};
            int prev = (state && state->pitch != REST) ? state->pitch : NONE;
            int before = NONE; /* the pitch two notes back, NONE for a rest or none */
            if (state && i >= 2 && state->parent >= 0 && layers[i - 2][state->parent].pitch != REST) {
                before = layers[i - 2][state->parent].pitch;
            }
            for (int h = low; h <= high; h++) {
                if (!((scale >> mod12(h)) & 1u)) {
                    continue;
                }
                if (mp != NONE && (below ? h >= mp : h <= mp)) {
                    continue;
                }
                if (b != NONE && h <= b) {
                    continue;
                }
                double cost = base;
                if (mp != NONE) {
                    int interval = abs(mp - h) % 12;
                    if (strong) {
                        if (!in_pcs(pcs, pc_count, h)) {
                            continue;
                        }
                        if (interval == 3 || interval == 4 || interval == 8 || interval == 9) {
                            /* a third or a sixth */
                        } else if (interval == 7) {
                            cost += 1;
                        } else if (interval == 0) {
                            cost += 2;
                        } else {
                            continue;
                        }
                    } else {
                        if (!in_pcs(pcs, pc_count, h)) {
                            if (prev == NONE || abs(h - prev) > 2) {
                                continue;
                            }
                            cost += 1;
                        }
                        if (interval == 1 || interval == 2 || interval == 10 || interval == 11) {
                            cost += 1;
                        }
                    }
                } else if (strong && !in_pcs(pcs, pc_count, h)) {
                    continue;
                }
                if (prev != NONE) {
                    int leap = abs(h - prev);
                    if (leap > 12) {
                        continue;
                    }
                    cost += leap == 0 ? 2 : leap <= 2 ? 0 : leap <= 4 ? 0.5 : leap <= 7 ? 1.5 : 3;
                    if (before != NONE) {
                        if (abs(prev - before) >= 5 && !(abs(h - prev) <= 2 && (h - prev) * (prev - before) < 0)) {
                            cost += 1;
                        }
                        if (!in_pcs(prev_pcs, prev_pc_count, prev) && abs(h - prev) > 2) {
                            continue; /* a non-chord tone is left by step */
                        }
                    }
                    if (pm != NONE && mp != NONE && pm != mp && parallel(pm, prev, mp, h)) {
                        continue;
                    }
                    if (pb != NONE && b != NONE && pb != b && parallel(pb, prev, b, h)) {
                        continue;
                    }
                }
                children[made++] = (BeamNode){cost + (double)fill_rng_below(rng, 1000) * 1e-6, h, (int)s};
            }
        }
        qsort(children, made, sizeof(BeamNode), compare_nodes);
        sizes[i] = made < BEAM ? made : BEAM;
        memcpy(layers[i], children, sizes[i] * sizeof(BeamNode));
    }
    /* the cheapest path of the last layer, followed back */
    if (n > 0) {
        int at = 0;
        for (size_t i = n; i-- > 0;) {
            if (layers[i][at].pitch != REST && written != NULL) {
                written[(*written_count)++] = (LinesWritten){onsets[i].at, onsets[i].duration, layers[i][at].pitch, 0};
            }
            if (layers[i][at].pitch != REST) {
                report->notes++;
            }
            at = layers[i][at].parent;
        }
    }
    report->onsets += n;
    free(onsets);
    free(layers);
    free(sizes);
    free(children);
    return PLAN_OK;
}

static int compare_written(const void *left, const void *right) {
    const LinesWritten *a = (const LinesWritten *)left;
    const LinesWritten *b = (const LinesWritten *)right;
    return rational_cmp(a->onset, b->onset);
}

bool counter_melody_write(Plan *plan, const struct LinesContext *context, LinesSide side, FillRng *rng, LinesCounterReport *report) {
    memset(report, 0, sizeof(*report));
    LinesWritten *written = (LinesWritten *)malloc(ONSETS_MAX * (context->section_count + 1) * sizeof(LinesWritten));
    if (written == NULL) {
        return false;
    }
    size_t written_count = 0;
    bool ok = true;
    for (size_t s = 0; ok && s < context->section_count; s++) {
        Rational section_end = position_add(context->sections[s].span.start, context->sections[s].span.length);
        size_t first = 0, count = 0;
        for (size_t i = 0; i < context->melody_count; i++) {
            const Rational *onset = &context->melody[i].onset;
            if (rational_cmp(*onset, context->sections[s].span.start) >= 0 && rational_cmp(*onset, section_end) < 0) {
                if (count == 0) {
                    first = i;
                }
                count++;
            }
        }
        if (count == 0) {
            continue;
        }
        size_t before = written_count;
        ok = write_section(context, first, count, side, rng, written, &written_count, report) == PLAN_OK;
        /* the path was followed back: put this section's notes in time order, each in the melody span it sounds in, cut at the span's end */
        qsort(written + before, written_count - before, sizeof(LinesWritten), compare_written);
        size_t kept = before;
        for (size_t i = before; i < written_count; i++) {
            for (size_t m = 0; m < context->melody_span_count; m++) {
                const LinesMelodySpan *span = &context->melody_spans[m];
                Rational span_end = position_add(span->range.start, span->range.length);
                if (rational_cmp(written[i].onset, span->range.start) >= 0 && rational_cmp(written[i].onset, span_end) < 0) {
                    LinesWritten note = written[i];
                    note.span = m;
                    if (rational_cmp(position_add(note.onset, note.duration), span_end) > 0) {
                        note.duration = position_sub(span_end, note.onset);
                    }
                    written[kept++] = note;
                    break;
                }
            }
        }
        report->notes -= written_count - kept; /* a note outside every melody span is not written */
        written_count = kept;
    }
    report->rests = report->onsets - report->notes;
    ok = ok && lines_add_voice_spans(plan, context, LINES_VOICE_COUNTER, written, written_count) == PLAN_OK;
    free(written);
    return ok;
}
