#ifndef URSATZ_COMPOSER_TEXTURE_INTERNAL_H
#define URSATZ_COMPOSER_TEXTURE_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>

#include <ursatz_composer/accompaniment.h>

#include "harmony/harmony_internal.h"
#include "structure/plan_util.h"
#include "util/position.h"

/* Time inside the operator is a Rational position in whole notes from the start of the target (util/position.h). */
#define ACCOMP_VOICES 8 /* a voicing of up to 8 members (R-731): the pattern writes voices 1 to 3, a voiced block up to 8 */
#define ACCOMP_MAX_NOTES 256
#define ACCOMP_MAX_BEATS 64
#define ACCOMP_PAYLOAD_MAGIC 0x41434331UL
/* An eighth note, the step of the arpeggiated and Alberti figures. */
#define ACCOMP_EIGHTH ((Rational){1, 8})


/* The most notes of an accompaniment motive. */
#define ACCOMP_MAX_MOTIVE 64

/* One note of an accompaniment motive: positions from the start of the motive. */
typedef struct {
    Rational onset;
    Rational duration;
    int pitch;
} AccompMotiveNote;

/* What the operator reads from the plan: the target, the chords, the bass and the melody it is written under. */
typedef struct {
    LaneSpanId target;
    int base;          /* the voice of the target: 1 for the accompaniment, 11 or 21 for a layer of the lines pass (R-822); voices base + 1 and base + 2 are read and the candidate's voices are written from base */
    NodeId owner;
    PlanSpan span;
    SpelledKey key;
    PlanMeter meter;
    PlanAccompanimentPattern pattern; /* as asked: ANY or one */
    const PatternEntry *entry;        /* the K11 accompaniment entry of the pattern ENTRY, from the snapshot of composer_chords; else NULL */
    PatternEntry hits_entry;          /* the figure of an accented section (pattern HITS, R-798): entry points at it and the pattern is read as ENTRY */
    int texture;                      /* a StandardTexture, or -1 */
    int low;
    int high;
    bool compound;
    Rational length;
    Rational beat;  /* the pattern's beat: the meter's beat, or the dotted quarter of a compound meter */
    Rational cell;  /* a cell of the meter (the places in a bar a chord may start) */
    Rational bar;
    Rational phase; /* from the bar line at or before the target's start to its start */
    size_t chord_count;
    Rational chord_start[HARMONY_MAX_CHORDS + 1]; /* the last entry is the length */
    int chord_pcs[HARMONY_MAX_CHORDS][4];     /* root, third, fifth and seventh, as pitch classes */
    size_t chord_pc_count[HARMONY_MAX_CHORDS];
    bool chord_colored[HARMONY_MAX_CHORDS];  /* a color chord (R-727): the voicing is chord_voice, the tones of the type */
    int chord_voice[HARMONY_MAX_CHORDS][3];  /* its three voiced pitch classes: third, added tone or seventh, ninth (no fifth); a quartal chord's upper members */
    unsigned chord_mask[HARMONY_MAX_CHORDS];
    /* The block voicing (R-731): its entry, and per chord whether it sounds there and the pitch classes of its members. */
    const VoicingEntry *voicing;
    bool chord_voiced[HARMONY_MAX_CHORDS];
    unsigned chord_voicing_mask[HARMONY_MAX_CHORDS];
    AccompLine bass[ACCOMP_MAX_LINE];
    size_t bass_count;
    AccompLine melody[ACCOMP_MAX_LINE];
    size_t melody_count;
    LaneSpanId voice_span[ACCOMP_VOICES]; /* the span of each voice that is there to be written, else none */
    /* The motive of the pattern MOTIVE; empty (motive_count 0) for the other patterns. */
    AccompMotiveNote motive[ACCOMP_MAX_MOTIVE];
    size_t motive_count;
    Rational motive_length;  /* where the motive's last note ends */
    Rational liquidate_from; /* from the target's start: the motive is liquidated from here (the last bar of the
                                section); at or past length when the target does not end the section */
    const ComposerChords *composer_chords; /* the chord types the chords are read with (R-728); NULL: the fallback tables */
} AccompContext;

/* The register a pattern of the snapshot writes in by its layer when the plan names none (R-792); chords and pad take PLAN_ACCOMPANIMENT_DEFAULT_LOW and _HIGH. */
#define ACCOMP_LAYER_BASS_LOW 36
#define ACCOMP_LAYER_BASS_HIGH 60
#define ACCOMP_LAYER_ARPEGGIO_LOW 43
#define ACCOMP_LAYER_ARPEGGIO_HIGH 72

typedef struct {
    Rational onset;
    Rational duration;
    int pitch;
} AccompNote;

/* A candidate's payload: the pattern, the notes of each voice (index 0 is voice 1, the top), and how it was voiced. */
typedef struct {
    unsigned long magic;
    PlanAccompanimentPattern pattern;
    size_t voices; /* how many voices the pattern writes */
    size_t note_count[ACCOMP_VOICES];
    AccompNote notes[ACCOMP_VOICES][ACCOMP_MAX_NOTES];
    /*
     * The beats of the pattern: each chord is cut into beats from its start, the last of a chord cut at its end, so a
     * chord of any length in beats has whole beats and, when the chord is shorter than a beat or not a whole number of
     * them, a short one. Notes and voicings are indexed by these.
     */
    size_t beat_count;
    Rational beat_start[ACCOMP_MAX_BEATS];
    Rational beat_end[ACCOMP_MAX_BEATS];
    bool voiced[ACCOMP_MAX_BEATS];
    /* How each beat was voiced, low to high: three notes, or two where the window leaves no room for three. */
    size_t voicing_size[ACCOMP_MAX_BEATS];
    int voicing[ACCOMP_MAX_BEATS][ACCOMP_VOICES];
} AccompCandidate;

/* Reads a target; false when it is not one the operator applies to. */
bool accomp_read(const Plan *plan, LaneSpanId target, const ComposerChords *chords, AccompContext *out);
/* The same read for a target that is voice `base` (accomp_read is base 1). */
bool accomp_read_at(const Plan *plan, LaneSpanId target, int base, const ComposerChords *chords, AccompContext *out);

/*
 * The figure of an accented section (R-798): `chord` steps on the eighths of the accents (onsets in beats from the barline), `rest` elsewhere, one bar of steps (8 in
 * 4/4, 6 in 3/4 and 6/8, 4 in 2/4). False for no accent, an onset past the bar or off the eighth grid, or a meter of more steps than a figure holds.
 */
bool accent_hits_figure(const PlanMeter *meter, const Rational *accents, size_t count, PatternAccompaniment *out);

/* The pitch classes of a chord in the key, root first (3 or 4 of them). */
bool accomp_chord_tones(const ComposerChords *chords, const SpelledKey *key, const PhraseChord *chord, int pcs[4], size_t *count);
void accomp_color_voice(const ComposerChords *chords, const SpelledKey *key, const PhraseChord *chord, int out[3], bool *colored);
/* Sets the block voicing of a read context: which chords sound it, and the pitch classes of its members (a NULL voicing or snapshot sounds none). */
void accomp_set_voicing(AccompContext *context, const KnowledgeSnapshot *knowledge, const VoicingEntry *voicing);
/* The span of an inner voice (2 or 3) that is to be written with a target: none, or an open one over the same time. */
bool accomp_read_voice(const Plan *plan, int voice, PlanSpan span, LaneSpanId *out);

/* Sets every position of a context to 0, so a context that is not read still holds valid Rationals. */
void accomp_context_zero(AccompContext *context);

/* The index of the chord sounding at a position of the target. */
size_t accomp_chord_at(const AccompContext *context, Rational position);

/*
 * Whether the pattern can be written in the meter, and under the texture asked for when the pattern is ANY. A pattern with a figure
 * (the four and ENTRY) needs its K11 entry in the snapshot, and a meter its entry allows (`compound`); ENTRY only when it is the one asked.
 */
bool accomp_pattern_allowed(const AccompContext *context, PlanAccompanimentPattern pattern);
const char *accomp_pattern_name(PlanAccompanimentPattern pattern);

/* The distance in semitones between two voicings, voice by voice from the top. */
long accomp_voicing_distance(const int *a, size_t a_size, const int *b, size_t b_size);

/* Builds one accompaniment in the pattern, choosing only with rng. False when a beat cannot be voiced. */
bool accomp_build(const AccompContext *context, PlanAccompanimentPattern pattern, FillRng *rng, AccompCandidate *out);

/*
 * Whether standard-texture's analysis hears the melody, the bass and the candidate, as three tracks (the melody the
 * first, the bass the second, the accompaniment the third, its voices the voices of the track), as the texture the
 * target asks for or its category in every measure of the span. *heard is meaningful on true; false when the analysis
 * could not be run.
 */
bool accomp_hear(const AccompContext *context, const KnowledgeSnapshot *knowledge, const AccompCandidate *candidate,
                 bool *heard);

/* Judges a candidate against the plan: hard rules, and the soft ones held of those that apply. */
typedef struct {
    const char *hard; /* NULL when no hard rule is broken, else which */
    unsigned held;
    unsigned total;
} AccompVerdict;

/* knowledge: what the Analyzer hears the candidate with; NULL: a candidate with a texture asked for does not hold it. */
void accomp_judge(const AccompContext *context, const KnowledgeSnapshot *knowledge, const AccompCandidate *candidate,
                  AccompVerdict *verdict);

#endif
