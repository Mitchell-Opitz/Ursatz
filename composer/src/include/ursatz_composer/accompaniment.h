#ifndef URSATZ_COMPOSER_ACCOMPANIMENT_H
#define URSATZ_COMPOSER_ACCOMPANIMENT_H

#include <stdbool.h>
#include <stddef.h>

#include <theory/knowledge/knowledge_snapshot.h>

#include <plan/plan_constraint.h>
#include <ursatz_composer/fill_loop.h>
#include <ursatz_composer/fill_operator.h>
#include <ursatz_composer/harmony_chords.h>

/*
 * The accompaniment operator: a Fill operator for the inner voice lanes (R-065). It reads a harmony lane, a bass lane
 * and a melody lane that are already written (Realized or Given, never open) and writes an accompaniment under the
 * melody and over the bass, in the inner voices 1 to 3.
 *
 * A target is a Constrained inner voice span, voice 1, with an ACCOMPANIMENT constraint (constraint.h) on the span or
 * on its owner, over the time of a harmony target: the chord spans under it tile it exactly, its bass and melody are
 * written, and it lies in one key. The other voices the pattern needs, 2 and 3, are Constrained spans over the same
 * time, or are not there at all; one candidate writes every voice (the voices the pattern does not use are written
 * empty, a span with no notes). Anything else, the operator does not apply to.
 *
 * The patterns sit on the meter's beat (PlanMeter.beat_unit; the dotted beat in a compound meter, 6/8):
 *   block        the chord on each beat, held to the next, one chord tone per voice (voices 1 to 3, top to bottom);
 *   arpeggiated  the chord's tones, rising then falling, one per eighth, in voice 1;
 *   Alberti      low, high, middle, high in eighths, in voice 1; simple meters only;
 *   oom-pah      a rest on the strong beats (the bass sounds them) and the chord on the weak ones, as the block does.
 * The tones come from the harmony lane's numerals in the key. A chord is voiced in the position closest to the one
 * before it (the fewest semitones moved), inside the constraint's low to high, above the bass note sounding with it
 * and below the lowest melody note sounding with it. ANY chooses among the patterns the meter allows, and the
 * texture asked for allows: a homophonic texture every pattern, homorhythm the block only. Every choice that is not
 * forced comes from the run's rng.
 */

#define ACCOMPANIMENT_OPERATOR_NAME "accompaniment"

#define ACCOMPANIMENT_DEFAULT_CANDIDATES 4

typedef struct {
    size_t candidates; /* the accompaniments proposed; 0 means ACCOMPANIMENT_DEFAULT_CANDIDATES */
    /* The knowledge the Analyzer hears a candidate's texture with (the call context's snapshot); NULL: no candidate holds its texture. */
    const KnowledgeSnapshot *knowledge;
    /*
     * A K3 voicing (R-731, "block" only): a chord whose basic type the voicing fits, and whose members all lie in the key's material on its
     * root, sounds the members on the root as one block, the lowest note the root's from C3 (MIDI 48) up, in as many inner voices as the
     * voicing has members (up to 8). Another chord, and a block where the block would not lie above the bass and below the melody, is voiced
     * as without it. NULL: no voicing.
     */
    const VoicingEntry *voicing;
} AccompanimentParams;

AccompanimentParams accompaniment_params_default(void);

/*
 * The checker for this operator's candidates; pass it as FillConfig.checker. Hard rules reject a candidate: every
 * note a chord tone of the harmony sounding at its start, inside the range, and above the bass and below the melody at
 * every moment it sounds. Soft, the score being the share that hold: the candidate moves fewer than 3 semitones per
 * voice per chord change on average. A candidate of another operator goes to harmony_phrase_checker.
 */
bool accompaniment_checker(const Plan *plan, FillTarget target, const FillOperator *operator_,
                           const FillCandidate *candidate, void *context, FillCheck *out);

/*
 * Registers the operator with these parameters. The registry keeps the pointer, not a copy, so params must outlive
 * it (NULL means the defaults).
 */
FillResult accompaniment_register(FillOperatorRegistry *registry, const AccompanimentParams *params, const ComposerChords *chords);

/*
 * Writes one accompaniment layer of the lines pass (R-822): the target, an inner voice `base` span Constrained with an accompaniment constraint of the
 * pattern ENTRY (pattern_id set), is read at that base voice, and up to `attempts` candidates are built with `rng` and judged as the operator judges
 * them; the first that no hard rule refuses is written in the voices base to base + 7 (spans over the target's time, Realized). False, nothing written,
 * when none is, or when the target cannot be read.
 */
bool accomp_write_layer(Plan *plan, LaneSpanId target, int base, const ComposerChords *chords, const AccompanimentParams *params, FillRng *rng,
                        size_t attempts);

/*
 * After the bass is written, an accented section's bass note that sounds across an accent onset is split there into two notes of the same pitch (R-798): the
 * second a new note (id 0 until the plan writes it) made from the first by PLAN_NOTE_FROM_COPY. A Given bass span is left as it is. PLAN_OK, or the plan's error.
 */
PlanResult accent_hits_split_bass(Plan *plan);

#endif
