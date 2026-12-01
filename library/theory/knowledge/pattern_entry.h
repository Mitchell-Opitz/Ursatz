#ifndef URSATZ_THEORY_KNOWLEDGE_PATTERN_ENTRY_H
#define URSATZ_THEORY_KNOWLEDGE_PATTERN_ENTRY_H

#include <stdbool.h>
#include <stddef.h>

/*
 * K11 pattern (target architecture 5.2, R-745): a rhythm cell, one bar of a meter with the jobs it serves, or an accompaniment
 * pattern, the figure written for each unit of a bar. A rhythm is a note-list text (`x` sounds, `r` rests, then a colon and a
 * duration); the loader checks its tokens and that the durations fill one bar, the Composer's note-list reader reads it. An
 * accompaniment is read in steps on a beat or an eighth grid: `rest`, `chord` (every voice of the chord), `member` (one member of the
 * voicing, 0 to 7), `bass_octave` (the bass note an octave up) or a `role` step (P73, R-792: the chord's root, third, fifth, seventh, color
 * or bass, the `octave`-th pitch of its class above the beat window's low, with `or` roles for a chord that lacks it); `by_meter` replaces
 * the steps for a meter that has its own. An accompaniment may name its `layer` (the register it writes in), its `character` and its `pedal` (R-829). A
 * snapshot owns it; the strings live as long as the snapshot.
 */

#define PATTERN_STEP_MAX 16
#define PATTERN_METER_MAX 4
#define PATTERN_OR_MAX 3
#define PATTERN_CHARACTER_MAX 4

/* The jobs a rhythm cell serves, as bits of PatternRhythm.jobs. */
#define PATTERN_JOB_RUNNING 1u
#define PATTERN_JOB_LONG 2u
#define PATTERN_JOB_SYNCOPATED 4u
#define PATTERN_JOB_CADENCE 8u

typedef enum {
    PATTERN_STEP_REST,
    PATTERN_STEP_CHORD,
    PATTERN_STEP_MEMBER,
    PATTERN_STEP_BASS_OCTAVE,
    PATTERN_STEP_ROLE
} PatternStepKind;

/* The chord member a role step writes (R-792). */
typedef enum {
    PATTERN_ROLE_ROOT,
    PATTERN_ROLE_THIRD,
    PATTERN_ROLE_FIFTH,
    PATTERN_ROLE_SEVENTH,
    PATTERN_ROLE_COLOR,
    PATTERN_ROLE_BASS
} PatternRole;

/* The register an accompaniment writes in when the plan names none (R-792): bass 36 to 60, chords 48 to 67, arpeggio 43 to 72, pad 48 to 67. */
typedef enum {
    PATTERN_LAYER_CHORDS, /* the default */
    PATTERN_LAYER_BASS,
    PATTERN_LAYER_ARPEGGIO,
    PATTERN_LAYER_PAD
} PatternLayer;

typedef struct {
    const char *meter; /* "2/4", "3/4", "4/4" or "6/8" */
    const char *rhythm;
    unsigned jobs;
} PatternRhythm;

typedef struct {
    PatternStepKind kind;
    int member; /* the voicing member of a PATTERN_STEP_MEMBER, 0 to 7 */
    PatternRole role;        /* a PATTERN_STEP_ROLE */
    unsigned char octave;    /* 0 to 2: the octave-th pitch of the role's class at or above the beat window's low */
    size_t or_count;         /* the roles tried, in order, when the chord lacks the role or the pitch leaves the beat window */
    PatternRole or[PATTERN_OR_MAX];
} PatternStep;

/* The sustain pedal an accompaniment asks for (R-829): none, or one pedal per chord. */
typedef enum { PATTERN_PEDAL_NONE, PATTERN_PEDAL_CHORD } PatternPedal;

typedef struct {
    bool beat_grid; /* a step is a beat; else an eighth */
    bool compound;  /* false: the pattern is not written in a compound meter */
    bool planing;   /* true: each later chord keeps the first chord's voicing shape (R-763); absent is false */
    PatternLayer layer;
    PatternPedal pedal; /* the sustain pedal on a keyboard part (R-829); absent is NONE */
    unsigned character_count;
    const char *character[PATTERN_CHARACTER_MAX]; /* lyrical, driving, dance, calm, bright, dark (static words) */
    size_t step_count;
    PatternStep steps[PATTERN_STEP_MAX];
    size_t meter_count;
    struct {
        char meter[8];
        size_t step_count;
        PatternStep steps[PATTERN_STEP_MAX];
    } meters[PATTERN_METER_MAX];
} PatternAccompaniment;

/* What a K11 entry is: a rhythm cell (the `rhythm` member), an accompaniment (`accompaniment`) or a drum groove (`groove`, R-823). */
typedef enum { PATTERN_KIND_RHYTHM, PATTERN_KIND_ACCOMPANIMENT, PATTERN_KIND_GROOVE } PatternKind;

#define PATTERN_GROOVE_ROWS_MAX 8
#define PATTERN_GROOVE_UNITS_MAX 32

/* One drum of a groove: its General MIDI key (from percussion_map_drum) and a text of `x` (a hit) and `.` for each grid unit of one bar. */
typedef struct {
    int key;
    char hits[PATTERN_GROOVE_UNITS_MAX + 1];
} PatternGrooveRow;

/*
 * A drum groove (R-823): one bar of rows for a meter on an eighth or sixteenth grid, and optionally the rows of a section's last bar (`fill`). The
 * rows and the fill's rows are in ascending key order, which is R-823's order of the drums.
 */
typedef struct {
    int beats_per_bar;
    int beat_unit;
    bool sixteenth; /* a unit is a sixteenth, else an eighth */
    size_t units;   /* the grid units of one bar, the length of every row */
    size_t row_count;
    PatternGrooveRow rows[PATTERN_GROOVE_ROWS_MAX];
    size_t fill_count;
    PatternGrooveRow fill[PATTERN_GROOVE_ROWS_MAX];
    unsigned character_count;
    const char *character[PATTERN_CHARACTER_MAX];
} PatternGroove;

typedef struct {
    const char *id;
    const char *name;
    PatternKind kind;
    PatternRhythm rhythm;
    PatternAccompaniment accompaniment;
    PatternGroove groove;
} PatternEntry;

#endif
