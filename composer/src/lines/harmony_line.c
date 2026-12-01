#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <model/pitch/midi_pitch.h>

#include "lines/lines_internal.h"
#include "util/position.h"

/*
 * The harmony line (R-820). Per melody note, in time order, outside the break bars: the diatonic third and sixth on the line's side that
 * are in the key's material, in the register and more than 2 semitones above the bass sounding then; cost 0 for a chord tone, else 3 on a
 * strong position and 1 elsewhere, plus a quarter of the leap from the previous harmony note, plus 0.5 for the interval not preferred, plus
 * 100 for parallel fifths or octaves with the bass. The cheapest wins (ties: the preferred interval, then the pitch nearer the melody)
 * unless its cost is 100 or more or 3 or more on a strong position. Otherwise, and in a break bar, the line holds the previous note when it is
 * a chord tone on its side making a third, fifth or sixth with the melody above the bass, else takes the chord tone on its side at least 3
 * semitones from the melody (unison, third, fifth or sixth) nearest the previous note, else rests. In a break bar equal notes in a row join.
 */

#define NONE INT_MIN

static int mod12(int value) {
    return pitch_class_of_midi(value);
}

static bool perfect(int a, int b) {
    int interval = mod12(a - b);
    return interval == 0 || interval == 7;
}

/* Parallel fifths or octaves: the two voices move (the first one) from perfect intervals to the same interval class. */
static bool parallel(int prev_a, int prev_b, int a, int b) {
    if (prev_a == NONE || prev_b == NONE || a == NONE || b == NONE || prev_a == a) {
        return false;
    }
    return perfect(prev_a, prev_b) && perfect(a, b) && mod12(prev_a - prev_b) == mod12(a - b);
}

static bool consonant_interval(int a, int b, bool with_unison) {
    int interval = abs(a - b) % 12;
    return interval == 3 || interval == 4 || interval == 7 || interval == 8 || interval == 9 || (with_unison && interval == 0);
}

static bool in_pcs(const int *pcs, size_t count, int midi) {
    for (size_t i = 0; i < count; i++) {
        if (pcs[i] == mod12(midi)) {
            return true;
        }
    }
    return false;
}

static bool is_break_bar(const LinesContext *context, const LinesHarmony *request, long long bar) {
    for (size_t i = 0; i < request->break_count; i++) {
        if (request->break_bars[i] == bar) {
            return true;
        }
    }
    if (request->break_cadence) {
        for (size_t s = 0; s < context->section_count; s++) {
            for (size_t p = 0; p < context->sections[s].phrase_count; p++) {
                long long last = position_floor_units(position_sub(context->sections[s].phrase_end[p], context->bar), context->bar) + 1;
                if (last == bar) {
                    return true;
                }
            }
        }
    }
    return false;
}

typedef struct {
    int kind; /* 0 third, 1 sixth */
    int midi;
    double cost;
} Candidate;

PlanResult harmony_line_write(Plan *plan, const LinesContext *context, const LinesHarmony *request, LinesHarmonyReport *report) {
    LinesWritten *written = (LinesWritten *)malloc((context->melody_count + 1) * sizeof(LinesWritten));
    bool *in_break = (bool *)calloc(context->melody_count + 1, sizeof(bool));
    if (written == NULL || in_break == NULL) {
        free(written);
        free(in_break);
        return PLAN_ERR_ALLOC;
    }
    memset(report, 0, sizeof(*report));
    size_t count = 0;
    const bool below = request->side == LINES_BELOW;
    const int low = below ? 48 : 55;
    const int high = below ? 79 : 88;
    const int preferred = request->prefer_sixths ? 1 : 0;
    int prev = NONE, prev_bass = NONE;
    /* the melody spans in order: a note's span index is the span whose range holds it */
    for (size_t s = 0; s < context->melody_span_count; s++) {
        const LinesMelodySpan *span = &context->melody_spans[s];
        for (size_t k = 0; k < span->count; k++) {
            const LinesNote *note = &context->melody[span->first + k];
            const int melody = note->midi;
            int bass = NONE;
            lines_sounding(context->bass, context->bass_count, note->onset, &bass);
            const int *pcs;
            size_t pc_count = lines_chord_at(context, note->onset, &pcs);
            const unsigned scale = lines_scale_at(context, note->onset);
            const bool strong = lines_strong(context, note->onset);
            const bool broken = is_break_bar(context, request, lines_bar_of(context, note->onset));
            report->notes++;
            if (!broken) {
                Candidate best = {0, 0, 1e9};
                bool found = false;
                static const int INTERVALS[2][2] = {{3, 4}, {8, 9}};
                for (int kind = 0; kind < 2; kind++) {
                    for (int j = 0; j < 2; j++) {
                        int h = melody + (below ? -1 : 1) * INTERVALS[kind][j];
                        if (!((scale >> mod12(h)) & 1u) || h < low || h > high || (bass != NONE && h <= bass + 2)) {
                            continue;
                        }
                        double cost = in_pcs(pcs, pc_count, h) ? 0 : (strong ? 3 : 1);
                        if (prev != NONE) {
                            cost += abs(h - prev) / 4.0;
                        }
                        if (kind != preferred) {
                            cost += 0.5;
                        }
                        if (bass != NONE && prev != NONE && parallel(prev_bass, prev, bass, h)) {
                            cost += 100;
                        }
                        bool better = !found || cost < best.cost ||
                                      (cost == best.cost && ((kind == preferred && best.kind != preferred) ||
                                                             (kind == best.kind && abs(h - melody) < abs(best.midi - melody))));
                        if (better) {
                            best = (Candidate){kind, h, cost};
                            found = true;
                        }
                    }
                }
                if (found && best.cost < 100 && !(best.cost >= 3 && strong)) {
                    if (best.kind == 0) {
                        report->thirds++;
                    } else {
                        report->sixths++;
                    }
                    written[count++] = (LinesWritten){note->onset, note->duration, best.midi, s};
                    prev_bass = bass;
                    prev = best.midi;
                    continue;
                }
            }
            /* Hold the previous note when it is a chord tone on the line's side making a consonance with the melody above the bass. */
            if (prev != NONE && in_pcs(pcs, pc_count, prev) && (below ? prev < melody : prev > melody) &&
                consonant_interval(melody, prev, false) && (bass == NONE || prev > bass + 2) && !parallel(prev_bass, prev, bass, prev)) {
                report->held++;
                in_break[count] = broken;
                written[count++] = (LinesWritten){note->onset, note->duration, prev, s};
                prev_bass = bass;
                continue;
            }
            /* Else the chord tone on the line's side at least 3 semitones from the melody, nearest the previous note. */
            int chosen = NONE;
            const int target = prev != NONE ? prev : (below ? melody - 4 : melody + 4);
            for (int h = low; h <= high; h++) {
                if (!in_pcs(pcs, pc_count, h) || (below ? melody - h : h - melody) < 3 || (bass != NONE && h <= bass + 2) ||
                    !consonant_interval(melody, h, true) || (bass != NONE && parallel(prev_bass, prev, bass, h))) {
                    continue;
                }
                if (chosen == NONE || abs(h - target) < abs(chosen - target)) {
                    chosen = h;
                }
            }
            if (chosen != NONE) {
                report->chord++;
                in_break[count] = broken;
                written[count++] = (LinesWritten){note->onset, note->duration, chosen, s};
                prev_bass = bass;
                prev = chosen;
            } else {
                report->rests++;
            }
        }
    }
    /* In a break bar equal notes in a row join into one. */
    size_t joined = 0;
    for (size_t i = 0; i < count; i++) {
        if (joined > 0 && in_break[i] && written[joined - 1].span == written[i].span && written[joined - 1].midi == written[i].midi &&
            rational_cmp(position_add(written[joined - 1].onset, written[joined - 1].duration), written[i].onset) == 0) {
            written[joined - 1].duration = position_add(written[joined - 1].duration, written[i].duration);
            continue;
        }
        in_break[joined] = in_break[i];
        written[joined++] = written[i];
    }
    PlanResult result = lines_add_voice_spans(plan, context, LINES_VOICE_HARMONY, written, joined);
    free(written);
    free(in_break);
    return result;
}
