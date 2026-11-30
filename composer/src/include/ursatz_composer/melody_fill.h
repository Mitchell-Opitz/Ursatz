#ifndef URSATZ_COMPOSER_MELODY_FILL_H
#define URSATZ_COMPOSER_MELODY_FILL_H

#include <stdbool.h>

#include <ursatz_composer/fill_operator.h>
#include <ursatz_composer/harmony_chords.h>
#include <plan/plan_lanes.h>
#include <ursatz_composer/fill_loop.h>
#include <ursatz_composer/style.h>

/*
 * The melody operator: a Fill operator for the melody lane. It reads a harmony lane and a bass lane that are
 * already written (Realized or Given, never open) and writes the melody over them, carrying a motive's rhythm and
 * contour against the harmony.
 *
 * A target is a Constrained melody lane span (voice 0) that stands for the phrase and holds one placeholder note.
 * It must cover exactly the chord spans under it, which the bass spans tile, lie inside one meter lane span, have
 * a key lane span or key constraint over it, and carry a motive_ref constraint (constraint.h) on the span, or on
 * its owner, naming a motive node whose melody lane span is Given or Realized. The motive is the original when
 * that span is Given and a development (motive_develop.h) when it is Realized; the candidate's label says which.
 * Anything else, the operator does not apply to. The loop never offers a Given span, so Given melody is never
 * overwritten, and the harmony and bass lanes are never touched.
 *
 * The motive is realized at the start of the phrase (params.start_cell), keeping its rhythm and every pitch: each
 * note is aimed at its own pitch, moved by one octave for the whole idea (the one that puts every note in the range),
 * and a note that is a tone of every chord it sounds through stays. A clash stays when the NonChordTone framework labels
 * it as a figure (of any type: the motive's own escape tones and retardations too); otherwise it moves, to a pitch within
 * two semitones that re-forms its own figure, else to the nearest chord tone, and never in a way that breaks a hard
 * rule the motive does not. The last note of an idea that ends a cadence moves to the cadence's tone. A melody that
 * carries the motive is not rejected for the melodic rules the motive itself breaks. After the motive the notes are
 * generated: on a strong beat a chord tone, between them chord tones or non-chord tones of a figure params.nct_types
 * allows, approached and left as the NonChordTone framework defines the figure; the rhythm is the motive's again
 * (params.density 0), or an even subdivision of the cell. The melody is written as one Realized span over the phrase.
 *
 * The generated notes are shaped as one arch: a single highest note, the climax, placed about two thirds of the way
 * through (params.climax_position), approached from below and left downward, with no other note as high. A leap of a
 * fourth or more is followed by a step the other way where it can be, notes are not repeated needlessly, and no
 * note leaves params.range_low to params.range_high.
 */

#define MELODY_FILL_OPERATOR_NAME "melody-fill"

/* The non-chord tones the operator may write, as bits of MelodyFillParams.nct_types. */
#define MELODY_NCT_PASSING (1u << 0)
#define MELODY_NCT_NEIGHBOR (1u << 1)      /* upper and lower */
#define MELODY_NCT_APPOGGIATURA (1u << 2)  /* approached by leap, left by step the other way */
#define MELODY_NCT_SUSPENSION (1u << 3)    /* held into the next chord, left by step down */
#define MELODY_NCT_ANTICIPATION (1u << 4)  /* sounds the next chord's note early, then repeats it */
/* Figures only a realized motive's own notes add (R-336); the generator's defaults do not include them. */
#define MELODY_NCT_RETARDATION (1u << 5)   /* held into the next chord, left by step up; counts on a strong beat */
#define MELODY_NCT_ESCAPE (1u << 6)        /* left by a leap the other way after a step */
#define MELODY_NCT_DOUBLE_NEIGHBOR (1u << 7)
#define MELODY_NCT_CHANGING_TONE (1u << 8)

#define MELODY_KEEP_MAX 16 /* the most melodies keep may ask for */

/*
 * range_low and range_high are the melody voice's range, MIDI pitches both included. start_cell is the cell of
 * the phrase the motive starts on (0 is the first), the time before it a rest. nct_types is the set of
 * MELODY_NCT_ bits that may be written; none means every note is a chord tone. density is how many notes make
 * up a cell after the motive, or 0 for the motive's own rhythm over again. climax_position is how far through the
 * phrase the climax falls, in thousandths of its length (values above 1000 count as 1000). plain_shaping, false by
 * default, leaves out the shaping rules (phrase-ending reduction, waves, central range, monotony), which score
 * with the others; true gives the scores the checker gave before them.
 *
 * climax_rise is how far above the highest generated note a climax may be drawn, in scale steps (the peak is drawn
 * from 2 to climax_rise + 1 above it; default 4). climax_slack is how far, in thousandths of the phrase, the climax
 * may be from climax_position and still score as in place (default 150). second_nearest is the share of draws that
 * pick the second-nearest chord tone over the nearest where there is one, as numerator over denominator (default 1/3,
 * denominator at least 1). attempts is how many melodies are tried per call (default 48, 1 to 256), and
 * keep is how many of them are kept, repeats of an earlier one dropped (default 6, 1 to MELODY_KEEP_MAX).
 * weights is how many times each soft-rule group counts in a melody's score (see MelodyWeights; default 1 each).
 */

/*
 * How many times each group of soft rules counts in the checker's score: the share of soft rules held is
 * the sum of weight * held over the sum of weight * total. A weight of 0 leaves a group out of the score; 1 each
 * gives the score the checker gave before weights existed. melodic and against_bass are the standard-counterpoint
 * melodic and harmonic rules, tendency the resolution of tendency tones, climax the one-climax rule, contour the
 * climax's place and the contour score, ending_reduction, waves, central_range and monotony the shaping rules
 * (params.plain_shaping false), seam the rules at the join with the motive.
 */
typedef struct {
    unsigned melodic;
    unsigned against_bass;
    unsigned tendency;
    unsigned climax;
    unsigned contour;
    unsigned ending_reduction;
    unsigned waves;
    unsigned central_range;
    unsigned monotony;
    unsigned seam;
} MelodyWeights;

/*
 * The hard rules of the melody stage that a setting may waive (R-672), by the names the preferences use:
 * forbidden-leap, forbidden-outline, no-crossing, parallel-octaves, parallel-fifths, dissonance-against-bass and
 * strong-beat-chord-tone. The range, the stable tone of the cadence, the non-chord tone types and the other checks
 * cannot be waived.
 */
typedef enum {
    MELODY_RULE_FORBIDDEN_LEAP,
    MELODY_RULE_FORBIDDEN_OUTLINE,
    MELODY_RULE_NO_CROSSING,
    MELODY_RULE_PARALLEL_OCTAVES,
    MELODY_RULE_PARALLEL_FIFTHS,
    MELODY_RULE_DISSONANCE_AGAINST_BASS,
    MELODY_RULE_STRONG_BEAT_CHORD_TONE,
    MELODY_RULE_COUNT
} MelodyHardRule;

/*
 * The groups of soft rules of the melody stage that a setting may reverse (R-672), by the names the weights use (the
 * ten of MelodyWeights) and closure, leaps and register.
 */
typedef enum {
    MELODY_GROUP_MELODIC,
    MELODY_GROUP_AGAINST_BASS,
    MELODY_GROUP_TENDENCY,
    MELODY_GROUP_CLIMAX,
    MELODY_GROUP_CONTOUR,
    MELODY_GROUP_ENDING_REDUCTION,
    MELODY_GROUP_WAVES,
    MELODY_GROUP_CENTRAL_RANGE,
    MELODY_GROUP_MONOTONY,
    MELODY_GROUP_SEAM,
    MELODY_GROUP_CLOSURE,
    MELODY_GROUP_LEAPS,
    MELODY_GROUP_REGISTER,
    MELODY_GROUP_COUNT
} MelodySoftGroup;

/* The name of a group ("leaps"), or NULL outside the enum. */
const char *melody_soft_group_name(MelodySoftGroup group);

/* Finds a group by its name; false (and *group untouched) when the name is none. */
bool melody_soft_group_find(const char *name, MelodySoftGroup *group);

/* The name of a rule ("parallel-fifths"), or NULL outside the enum. */
const char *melody_hard_rule_name(MelodyHardRule rule);

/* Finds a rule by its name; false (and *rule untouched) when the name is none. */
bool melody_hard_rule_find(const char *name, MelodyHardRule *rule);

typedef struct MelodyFillParams {
    int range_low;
    int range_high;
    unsigned start_cell;
    unsigned nct_types;
    unsigned density;
    unsigned climax_position;
    bool plain_shaping;
    unsigned climax_rise;
    unsigned climax_slack;
    Rational second_nearest;
    unsigned attempts;
    unsigned keep;
    MelodyWeights weights;
    /*
     * Closure (phase L4, R-478): how many times the closure rules count for the target that ends the theme's last
     * cadence (closure_final) and for one that ends an earlier cadence, such as an antecedent's weak cadence
     * (closure_first). 0 (the default) leaves them out and draws no random number.
     */
    unsigned closure_final;
    unsigned closure_first;
    /*
     * Rhythm repetition (phase L4, R-479): the most bars in a row of two or more notes with one rhythm (onsets and
     * durations within the bar). 0 (the default) sets no cap and changes nothing.
     */
    unsigned rhythm_repeat_bars;
    /*
     * Line (phase L4, R-481): leap_weight scores a melody against leaps, counting each interval as the motif does
     * (a step under 3 semitones, a skip of 3 or 4, a leap of 5 or more, as skips_per_motif and leaps_per_motif
     * count) and twice when it lands on a strong beat; register_weight scores each idea for staying near the
     * register of the one before. 0 (the default) leaves them out and draws no random number.
     */
    unsigned leap_weight;
    unsigned register_weight;
    /*
     * Waived hard rules (R-672): the bits of MelodyHardRule the melody stage does not hold. A waived rule neither
     * refuses a candidate nor scores it. 0 (the default) waives none.
     */
    unsigned waive;
    /*
     * Reversed soft rule groups (R-672): the bits of MelodySoftGroup whose score counts what the candidate breaks in
     * place of what it holds, so a setting can ask for the opposite of a preference. 0 (the default) reverses none.
     */
    unsigned reverse;
    /*
     * Cadence held (P67, R-712): a target that ends a cadence ends on one note, held from its last downbeat to its end, on the
     * cadence's tone; a melody whose last note does anything else is refused (a check of its own, not one of the hard rules
     * `waive` names). false (the default) changes nothing and draws no random number.
     */
    bool cadence_long;
    /*
     * Color note (P69, R-732): in a modal key, the chance that a strong or long anchor whose chord offers one of the mode's
     * characteristic steps takes it: color_note draws in color_note + 1, the step when the draw is below color_note (0 to 20).
     * 0 never takes it and draws nothing; a major or minor key has no characteristic step and draws nothing at any value.
     */
    unsigned color_note;
    /*
     * The settings of single sections of a piece (P71, R-801): a melody span inside a section found here is filled with that entry's params in place
     * of these. Entries nest no further: the sections of an entry are not read. NULL, 0 (the default) is every section as these.
     */
    const struct MelodySectionParams *sections;
    size_t section_count;
} MelodyFillParams;

typedef struct MelodySectionParams {
    NodeId section;
    MelodyFillParams params;
} MelodySectionParams;

/*
 * The defaults: MIDI 60 to 84 (C4 to C6, the melody voice), start_cell 0, passing and neighbor tones only, the
 * motive's rhythm after the motive (density 0), the climax 667 thousandths of the way through, climax_rise 4,
 * climax_slack 150, second_nearest 1/3, attempts 48, keep 6, every weight 1 and closure_final, closure_first, rhythm_repeat_bars,
 * leap_weight, register_weight, waive and reverse 0, cadence_long false and color_note 2.
 */
MelodyFillParams melody_fill_params_default(void);

/*
 * The checker for this operator's candidates; pass it as FillConfig.checker. Hard rules reject a candidate and soft
 * rules score it, the score being the share that hold. It calls the frameworks and does not write their rules again:
 *   - NonChordTone: each melody note outside its chord is labeled by common-practice-minimal's labeler, and is
 *     rejected unless it is a figure params.nct_types allows, approached and left as the framework defines it;
 *   - standard-counterpoint melodic rules over the melody (forbidden leaps and outlines are hard; repeated notes,
 *     leap density and the like score), and its harmonic rules between the melody and the bass (voice crossing and
 *     parallel fifths and octaves are hard; direct perfects and the like score); a dissonance against the bass
 *     is allowed only in a non-chord tone or the chord's seventh, and imperfect consonances on strong beats score;
 *   - standard-harmony's resolution of the leading tone and of a chord's seventh from each chord to the next, the
 *     melody being the outer voice;
 * and the stable tone the cadence asks for at the end: the tonic for a PAC or a PC, the third for an IAC (the
 * soprano the harmony operators' recognizer is told). The one climax, its place, recovered leaps and few repeated
 * notes score. The strong beats must carry chord tones, and every note must be in the range. A candidate of
 * another operator goes to harmony_phrase_checker.
 */
bool melody_fill_checker(const Plan *plan, FillTarget target, const FillOperator *operator_,
                         const FillCandidate *candidate, void *context, FillCheck *out);

/*
 * The notes of a melody-fill candidate that carry the motive (the idea's realized notes, R-354), as melody_apply would
 * write them: onsets from the start of the target span, the pickup before them. *target is the span the candidate is for.
 * At most capacity notes are written and *count is how many. False for a candidate that is not a melody-fill payload, has
 * no note that carries the motive, or holds more of them than capacity.
 */
bool melody_candidate_realized(const FillCandidate *candidate, LaneSpanId *target, PlanNote *notes, size_t *count,
                               size_t capacity);

/*
 * Registers the operator with these parameters. The registry keeps the pointer, not a copy, so params must
 * outlive it (NULL means the defaults).
 */
FillResult melody_fill_register(FillOperatorRegistry *registry, const MelodyFillParams *params, const ComposerChords *chords);

#endif
