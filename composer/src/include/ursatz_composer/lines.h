#ifndef URSATZ_COMPOSER_LINES_H
#define URSATZ_COMPOSER_LINES_H

#include <stdbool.h>
#include <stddef.h>

#include <plan/plan.h>
#include <theory/knowledge/pattern_entry.h>
#include <ursatz_composer/harmony_chords.h>

/*
 * The lines pass (R-818): written on a composed theme's plan, after its melody, bass, chords and accompaniment, it adds lines of its own
 * as inner voices: a harmony line (R-820), and in later sections a counter-melody, accompaniment layers and drums. Each line is a lane span of
 * its voice over each melody span, with the melody span's owner and span, Realized, and a row of the plan's `lines` table (voice, role, name).
 * A plan the pass is not asked to write is not touched.
 *
 * The voice blocks: the accompaniment is voices 1 to 8, the arpeggio layer 11 to 18, the pad layer 21 to 28, the harmony line 31, the
 * counter-melody 32 and the drums 41 and up.
 */

#define LINES_VOICE_CHORDS 1
#define LINES_VOICE_ARPEGGIO 11
#define LINES_VOICE_PAD 21
#define LINES_VOICE_HARMONY 31
#define LINES_VOICE_COUNTER 32
#define LINES_VOICE_DRUMS 41

#define LINES_BREAKS_MAX 32

typedef enum { LINES_BELOW, LINES_ABOVE } LinesSide;

/*
 * The harmony line (R-820): `side` of the melody, the interval preferred (thirds, or sixths with prefer_sixths), and where it breaks away
 * from the melody: the bars of break_bars (from 1) and, with break_cadence, the last bar of each phrase.
 */
typedef struct {
    LinesSide side;
    bool prefer_sixths;
    bool break_cadence;
    size_t break_count;
    int break_bars[LINES_BREAKS_MAX];
} LinesHarmony;

/* One accompaniment layer asked for (R-822): a K11 accompaniment entry by id and the layer it plays as. */
typedef struct {
    char id[64];
    PatternLayer layer;
} LinesLayer;

/* What a layer did: over how many spans of the theme's accompaniment it was written, and in how many it rests (its draws all refused). */
typedef struct {
    char id[64];
    PatternLayer layer;
    size_t spans, empty;
} LinesLayerReport;

#define LINES_LAYERS_MAX 4

/* What the drums did: the groove, the bars written (over every section that is not material) and the notes. */
typedef struct {
    char groove[64];
    size_t bars, notes;
} LinesDrumsReport;

typedef struct {
    bool has_harmony;
    LinesHarmony harmony;
    bool has_counter; /* a counter-melody (R-821) on the side counter_side of the melody */
    LinesSide counter_side;
    size_t layer_count; /* accompaniment layers (R-822), 0 for none */
    LinesLayer layers[LINES_LAYERS_MAX];
    bool has_drums; /* drums (R-823) from the K11 groove `groove` */
    char groove[64];
} LinesRequest;

/* What the harmony line did: the melody notes, and how many were answered by a third, a sixth, a held note, a chord tone, or rested. */
typedef struct {
    size_t notes, thirds, sixths, held, chord, rests;
} LinesHarmonyReport;

/* What the counter-melody did: the onsets of its rhythm, the notes written and the rests among them. */
typedef struct {
    size_t onsets, notes, rests;
} LinesCounterReport;

typedef struct {
    bool has_harmony;
    LinesHarmonyReport harmony;
    bool has_counter;
    LinesCounterReport counter;
    size_t layer_count;
    LinesLayerReport layers[LINES_LAYERS_MAX];
    bool has_drums;
    LinesDrumsReport drums;
} LinesReport;

/*
 * Writes the lines `request` asks for on `plan`, with the chords of the call (its knowledge snapshot reads the chord types) and a seed for
 * the writers that draw. The plan's `lines` table gets a row for each line written (a voice already in the table has its row replaced). Only
 * the sections, melody spans and accompaniment spans starting at or after `from`, and before `to` when `to` is not 0, are written over (both
 * zero: the whole plan, as a theme's are). Nothing asked: the plan is untouched and the report is zero. PLAN_ERR_ALLOC, or a plan error
 * when a span cannot be written.
 */
PlanResult lines_write(Plan *plan, const LinesRequest *request, const ComposerChords *chords, unsigned long seed, Rational from, Rational to,
                       LinesReport *report);

#endif
