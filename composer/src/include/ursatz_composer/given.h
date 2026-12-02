#ifndef URSATZ_COMPOSER_GIVEN_H
#define URSATZ_COMPOSER_GIVEN_H

#include <stdbool.h>
#include <stddef.h>

#include <plan/plan_lanes.h>
#include <ursatz_composer/harmony_chords.h>
#include <plan/plan.h>

/*
 * Given material placed anywhere in a plan (R-071): a phrase's melody, a progression or a bass line, as Given lane
 * spans owned by a section, from a bar of it. The stages grow the form around the spans and fill the rest, never
 * changing them.
 *
 * `bar` counts from 0, the first bar of the section. Every call checks the whole of the material before it adds any
 * of it, so a refused call leaves the plan as it was. The section must be a theme section of the plan (not the
 * material section). The material:
 *   - lies inside the section: a span that would cross the section's end is GIVEN_ERR_PAST_END;
 *   - lies inside one key span of the key lane (GIVEN_ERR_KEY), in the plan's meter;
 *   - does not overlap a span of its lane that is already there (GIVEN_ERR_OVERLAP).
 *
 * A melody or a bass line is one lane span from the bar, as many whole bars long as the notes need; a note's offset is
 * from the start of that bar. A melody may open and end with a rest; a bass line is written without rests, its notes
 * filling the bars, because the bass lane is read as one unbroken line. A progression is one harmony span for each
 * chord, cells_per_chord harmony cells long (a cell is a beat or a half bar, as harmony_phrase.h has it); its numerals
 * are parsed in the mode of the key under them (harmony_roman_parse, then harmony_roman_parse_applied_inverted) and
 * GIVEN_ERR_BAD_NUMERAL names the first that cannot be read. Chords (plan_give_chords) are the same spans at exact onsets
 * and lengths from the section's start, off the cell grid too (R-208); the stages that write around them need the grid
 * (given_cell_length).
 */
typedef enum {
    GIVEN_OK = 0,
    GIVEN_ERR_NULL,
    GIVEN_ERR_NOT_SECTION, /* the node is not a theme section of the plan */
    GIVEN_ERR_BAD_NOTES,   /* no notes, a pitch outside 0 to 127, a note that overlaps another, a bass line with a rest */
    GIVEN_ERR_BAD_NUMERAL, /* a numeral that cannot be read, or no chords, or no cells for a chord */
    GIVEN_ERR_BAD_BAR,     /* the bar is outside the section */
    GIVEN_ERR_PAST_END,    /* the material would cross the section's end */
    GIVEN_ERR_KEY,         /* the material is not inside one key span */
    GIVEN_ERR_METER,       /* the section has no meter the harmony operators support */
    GIVEN_ERR_OVERLAP,     /* a span of the same lane is already there */
    GIVEN_ERR_NOT_REALIZED, /* the section to give is not realized: harmony, bass and melody are not all written */
    GIVEN_ERR_LENGTH,      /* the section to give is not as long as the section, pickup included */
    GIVEN_ERR_PLAN         /* the plan refused the span (allocation, or an unforeseen refusal) */
} GivenResult;

/* "ok", "not a theme section", "past the section's end" and so on. */
const char *given_result_name(GivenResult result);

/* A melody span, as long as the notes need in whole bars, Given. */
GivenResult plan_give_melody(Plan *plan, NodeId section, size_t bar, const PlanNote *notes, size_t count);

/*
 * The numerals, one chord each, cells_per_chord cells long, from the bar. Chords may begin anywhere a cell does, so a
 * progression may end inside a bar.
 */
GivenResult plan_give_progression(Plan *plan, NodeId section, size_t bar, const char *const *numerals, size_t count,
                                  size_t cells_per_chord);
GivenResult plan_give_progression_in(Plan *plan, const ComposerChords *chords, NodeId section, size_t bar, const char *const *numerals,
                                     size_t count, size_t cells_per_chord);

/* One chord at an exact place: onset from the section's start, length to its end. */
typedef struct {
    const char *numeral;
    Rational onset;
    Rational length;
} GivenChord;

/*
 * One Given harmony span for each chord, exactly its onset and length (not on the cell grid), numerals read as
 * plan_give_progression reads them. The chords lie inside the section, each inside one key span, clear of each other
 * and of the harmony already there; the meter must be one the harmony operators support. A refused call leaves the
 * plan as it was.
 */
GivenResult plan_give_chords(Plan *plan, NodeId section, const GivenChord *chords, size_t count);

/*
 * The same with the run's ComposerChords (R-729): a numeral that is not the key's own (bVI, iv in C major; IV in C minor) is read as a
 * borrowed chord, the plan's payload naming the material, when `chords` holds the snapshot. NULL is the plain forms above, which read
 * the key's own chords only.
 */
GivenResult plan_give_chords_in(Plan *plan, const ComposerChords *chords, NodeId section, const GivenChord *given, size_t count);

/*
 * The length of a harmony cell in the meter, in whole notes: the grid the harmony and bass operators write chords on (a
 * bar in 2/4 and 3/4, half a bar in 4/4 and 6/8). False for a meter they do not support. plan_give_chords takes a chord
 * anywhere, but a theme can only be written around chords that start on this grid.
 */
bool given_cell_length(const PlanMeter *meter, Rational *length);

/* A bass span, as long as the notes need in whole bars, Given. */
GivenResult plan_give_bass(Plan *plan, NodeId section, size_t bar, const PlanNote *notes, size_t count);

/*
 * A bass span that may rest (R-743): as plan_give_bass, but the notes need not fill the bars, so a gap between them, before the
 * first or after the last is a rest. A theme blueprint gives such a bass only under a Given melody.
 */
GivenResult plan_give_bass_with_rests(Plan *plan, NodeId section, size_t bar, const PlanNote *notes, size_t count);

/* The inner voices a span may be given in: voices 1 to 8 of the inner voice lane, as the accompaniment writes them. */
#define GIVEN_INNER_VOICES 8

/*
 * An inner voice span, as long as the notes need in whole bars, Given, in voice 1 to GIVEN_INNER_VOICES of the inner voice lane
 * (GIVEN_ERR_BAD_NOTES for another voice); rests are allowed as in a melody. A theme blueprint gives them in place of an
 * accompaniment.
 */
GivenResult plan_give_inner_voice(Plan *plan, NodeId section, size_t bar, int voice, const PlanNote *notes, size_t count);

/*
 * A realized section of another plan (a theme the theme command composed) given to a section of this one: its harmony,
 * bass, melody and inner voice spans become Given spans owned by the section, moved to its start and transposed by the
 * key difference between the two (the key lanes must have the same shape and mode), and its phrase and idea nodes are
 * copied under the section so that form_hear_in hears it as the theme it was. The section ends Realized, so no stage
 * targets it. References to motive nodes of the source plan are dropped: the plan holds none of them.
 *
 * The section must be a theme section of the plan with no nodes under it and nothing of the copy's lanes in it. The
 * source must be realized (GIVEN_ERR_NOT_REALIZED), as long as the section (GIVEN_ERR_LENGTH, which also refuses a
 * span that would start before the section's pickup) and in the same meter (GIVEN_ERR_METER). A refused call leaves
 * the plan as it was.
 */
GivenResult plan_give_section(Plan *plan, NodeId section, const Plan *source, NodeId source_section);

/*
 * plan_give_section with the copy's spans Realized, not Given (R-840): a section composed in another plan grafted into this one, its
 * lanes then belonging to the stage that wrote them, as the ending a piece composes from the loop before its lines is grafted into the
 * loop with them. The same refusals.
 */
GivenResult plan_graft_section(Plan *plan, NodeId section, const Plan *source, NodeId source_section);

/*
 * plan_give_section with the copy filtered before it is written (R-845): the melody or bass span of a resting line and the inner voice
 * spans of a resting voice are left out, and the notes of a line moved an octave are moved by 12 semitones (a pitch outside 0 to 127 is
 * GIVEN_ERR_PLAN). The harmony stays. The same refusals; a NULL arrangement is GIVEN_ERR_NULL.
 */
GivenResult plan_give_section_arranged(Plan *plan, NodeId section, const Plan *source, NodeId source_section,
                                       const PlanPassArrangement *arrangement);

/*
 * The parts of span that no Given span of the lane and voice covers, in time order: *out receives up to capacity
 * spans, and the count in all is returned. A span nothing Given touches is its own single gap; a span covered wholly
 * has none. The operators that open targets (grow-theme) open them only over the gaps.
 */
size_t given_gaps(const Plan *plan, PlanLaneKind lane, int voice, PlanSpan span, PlanSpan *out, size_t capacity);

/* Whether a Given span of the lane and voice overlaps the span. */
bool given_touches(const Plan *plan, PlanLaneKind lane, int voice, PlanSpan span);

/*
 * A copy of the Given material of a plan that the user placed (harmony, bass, melody and inner voice spans owned by a
 * section; the meter, the key and the motive m0 are the form's), to check after a run that nothing changed it.
 */
typedef struct GivenSnapshot GivenSnapshot;

/* NULL when out of memory; a plan with no such material gives a snapshot of none. */
GivenSnapshot *given_snapshot(const Plan *plan);
void given_snapshot_destroy(GivenSnapshot *snapshot);

/* One run of Given spans in a row (a progression is a span a chord), as the snapshot found it and as the plan holds it now. */
typedef struct {
    PlanLaneKind lane;
    int voice;
    NodeId owner;
    PlanSpan span;    /* from the start of the first span to the end of the last */
    size_t spans;
    bool unchanged;   /* every span is still there, still Given, with the same payload byte for byte */
} GivenReport;

/* The runs in the snapshot, in the order of their spans; up to capacity are written, the count in all is returned. */
size_t given_snapshot_report(const GivenSnapshot *snapshot, const Plan *plan, GivenReport *out, size_t capacity);

#endif
