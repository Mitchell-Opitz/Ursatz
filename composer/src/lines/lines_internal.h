#ifndef URSATZ_COMPOSER_LINES_LINES_INTERNAL_H
#define URSATZ_COMPOSER_LINES_LINES_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include <model/core/rational.h>
#include <plan/plan.h>
#include <plan/plan_lanes.h>
#include <ursatz_composer/harmony_chords.h>
#include <ursatz_composer/fill_rng.h>
#include <ursatz_composer/lines.h>

/* Private to composer/src/lines: what the writers of the lines pass read of a plan (lines_read.c). */

/* One note of the melody or the bass, in absolute whole-note positions, with the lane span it is in. */
typedef struct {
    Rational onset;
    Rational duration;
    int midi;
    LaneSpanId span;
} LinesNote;

/* The pitch classes of a chord over [start, end). */
typedef struct {
    Rational start;
    Rational end;
    int pcs[4];
    size_t pc_count;
} LinesChord;

/* A section that is not material or seam: its span and the end of each of its phrases. */
#define LINES_PHRASES_MAX 32
typedef struct {
    NodeId node;
    PlanSpan span;
    size_t phrase_count;
    Rational phrase_end[LINES_PHRASES_MAX]; /* where each phrase ends */
} LinesSection;

/* A stretch of the harmony in one key (consecutive chord spans with one tonic and one material): its span and the pitch-class mask of its material. */
typedef struct {
    PlanSpan span;
    unsigned scale; /* 12-bit mask over pitch classes of the key's material */
} LinesKeyRun;

/* One lane span of the melody, with its notes in time order (indices into LinesContext.melody). */
typedef struct {
    LaneSpanId span;
    NodeId owner;
    PlanSpan range;
    size_t first;
    size_t count;
} LinesMelodySpan;

typedef struct LinesContext {
    LinesNote *melody;
    size_t melody_count;
    LinesNote *bass;
    size_t bass_count;
    LinesChord *chords;
    size_t chord_count;
    LinesSection *sections;
    size_t section_count;
    LinesKeyRun *runs;
    size_t run_count;
    LinesMelodySpan *melody_spans;
    size_t melody_span_count;
    Rational bar;         /* the length of a bar in whole notes */
    Rational beat;        /* the length of a beat: a quarter in 4/4, a dotted quarter in 6/8 */
    int beats_per_bar;
    int beat_unit;
    bool compound;
    bool has_meter;
} LinesContext;

/*
 * Reads the notes of the melody and the bass, the chords and the keys of every section of the plan that is not material or seam, and its meter.
 * Sections and melody spans starting before `from`, or at or after `to` when `to` is not 0, are not read; the bass is read whole (the
 * writers test intervals against it). False (the context is left released) when the plan has no melody, no section or no meter, or on an
 * allocation failure.
 */
bool lines_read(const Plan *plan, const ComposerChords *chords, Rational from, Rational to, LinesContext *out);
void lines_context_free(LinesContext *context);

/* The MIDI number of the note of `notes` sounding at `at`, false for none. */
bool lines_sounding(const LinesNote *notes, size_t count, Rational at, int *midi);
/* The pitch classes of the chord at `at` into pcs (4), their count: 0 when no chord covers it. */
size_t lines_chord_at(const LinesContext *context, Rational at, const int **pcs);
/* The 12-bit scale mask of the section holding `at`, 0 for none. */
unsigned lines_scale_at(const LinesContext *context, Rational at);
/* True at the start of a bar, and in the middle of a 4-beat bar and at the second pulse of a compound 2-beat bar. */
bool lines_strong(const LinesContext *context, Rational at);

/* A line's note as it is written: its onset, duration and MIDI number, with the index of the melody span it is in. */
typedef struct {
    Rational onset;
    Rational duration;
    int midi;
    size_t span;
} LinesWritten;

/* Adds one inner voice lane span of `voice` over each melody span that has notes among `written` (count entries, in time order), with the melody
   span's owner and span, Realized; the notes are relative to the span's start. PLAN_OK, or the plan's error. */
PlanResult lines_add_voice_spans(Plan *plan, const LinesContext *context, int voice, const LinesWritten *written, size_t count);

/* The number of the bar (from 1) holding `at`. */
long long lines_bar_of(const LinesContext *context, Rational at);

/*
 * The accompaniment layers (R-822, layers.c): in each span of the theme's accompaniment (inner voice 1, an accompaniment constraint, in no material
 * section) voices 1 to 8 are cleared; the chords, arpeggio and pad layers are written in voices 1, 11 and 21 by the accompaniment stage (12 draws each) and
 * the bass layer figures the bass lane. `layers` are 1 to LINES_LAYERS_MAX distinct layers, `reports` one for each. `context` is a read of the plan before.
 */
PlanResult layers_write(Plan *plan, const LinesContext *context, const ComposerChords *chords, const LinesLayer *layers, size_t layer_count,
                        FillRng *rng, LinesLayerReport *reports, Rational from, Rational to);

/*
 * The drums (R-823, drums.c): the groove `groove_id` (a K11 groove of the plan's meter, read from the snapshot of `chords`) written over each section that is
 * not material, one inner voice from LINES_VOICE_DRUMS for each drum, with a row of the lines table `{voice, "drums", <drum name>}`. PLAN_ERR_BAD_PAYLOAD for
 * a groove the snapshot lacks or of another meter.
 */
PlanResult drums_write(Plan *plan, const LinesContext *context, const ComposerChords *chords, const char *groove_id, LinesDrumsReport *report);

/*
 * The harmony line (R-820, harmony_line.c): for each melody note outside a break bar the diatonic third or sixth on the line's side, else (and in a
 * break bar) a held note, a chord tone or a rest; one voice span of LINES_VOICE_HARMONY over each melody span that has a note. `report` counts what it did.
 */
PlanResult harmony_line_write(Plan *plan, const LinesContext *context, const LinesHarmony *request, LinesHarmonyReport *report);

#endif
