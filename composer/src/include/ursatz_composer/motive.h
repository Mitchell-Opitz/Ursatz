#ifndef URSATZ_COMPOSER_MOTIVE_H
#define URSATZ_COMPOSER_MOTIVE_H

#include <stdbool.h>
#include <stddef.h>

#include <analysis/motive/motive_sketch.h>
#include <analysis/motive/motive_tone_roles.h>
#include <theory/knowledge/knowledge_snapshot.h>

#include <plan/plan_constraint.h>
#include <plan/plan_lanes.h>
#include <plan/plan.h>

/*
 * A motive: a short pitch-and-rhythm cell, typically one bar or less, supplied
 * by the user. It enters the plan as Given material on a motive node (see
 * motive_attach) and later operators never change it.
 *
 * A motive is a plain value. Its notes are one voice on a timeline that starts
 * at 0, the start of a bar: a note's offset is its onset in whole notes, a gap
 * between two notes is a rest, and a first note that does not start at 0 means
 * the motive opens with a rest. Notes never overlap. The motive ends where its
 * last note ends, so a rest at the end is not part of it. A tie is not kept: a
 * tied pair is one longer note.
 *
 * Loading:
 *   - MIDI and MusicXML go through Ursatz's importers (midi_importer.h and
 *     musicxml_importer.h). The motive is the one voice the file holds. A file
 *     with notes sounding together, or in more than one MusicXML part, is
 *     MOTIVE_ERR_POLYPHONIC: no voice is chosen for the user and none is
 *     dropped.
 *   - A note list is compact text, see motive_from_notes_text.
 *   - JSON uses the plan format's vocabulary, see motive_from_json.
 *
 * Meter. A file that declares a meter supplies it, and a meter in the options
 * that differs is MOTIVE_ERR_METER, since it would change where the bars fall.
 * A file with no meter is 4/4 as Ursatz reads it, unless the options give one.
 * A note list has no meter of its own and needs one in the options; JSON may
 * carry one.
 *
 * Key. The options come first, then a key the input states (a file's key
 * signature with a major or minor mode, or a JSON "key"), both marked
 * MOTIVE_SKETCH_KEY_GIVEN. Otherwise the key is inferred from the pitches with
 * Ursatz's common-practice key identification, which needs all seven degrees of
 * a major or natural minor scale, and is marked MOTIVE_SKETCH_KEY_INFERRED. When the
 * pitches do not settle on one key it stays MOTIVE_SKETCH_KEY_UNSPECIFIED.
 */

#define MOTIVE_MAX_NOTES 64
#define MOTIVE_ERROR_LOCATION_MAX 128
#define MOTIVE_ERROR_MESSAGE_MAX 160
#define MOTIVE_MAX_CHORDS 8
#define MOTIVE_MAX_FEATURES 8
#define MOTIVE_FEATURE_LABEL_MAX 8

typedef enum {
    MOTIVE_OK = 0,
    MOTIVE_ERR_NULL,
    MOTIVE_ERR_ALLOC,
    MOTIVE_ERR_FORMAT,        /* an unknown format name */
    MOTIVE_ERR_SYNTAX,        /* text that is not a note list or not JSON */
    MOTIVE_ERR_VALUE,         /* a value that is not allowed: a pitch, a duration, an overlap, an unknown name */
    MOTIVE_ERR_EMPTY,         /* no notes */
    MOTIVE_ERR_TOO_MANY_NOTES,
    MOTIVE_ERR_POLYPHONIC,    /* notes sounding together, or more than one part */
    MOTIVE_ERR_METER,         /* no meter, or a meter that conflicts with the file's */
    MOTIVE_ERR_IMPORT         /* the Ursatz importer refused the file */
} MotiveResult;

/*
 * The motive is the library's MotiveSketch (analysis/motive_sketch.h) under the Composer's name (R-246, R-259); the
 * library defines it and its sub-types, and this header only names it. Its fields:
 *   notes[i].pitch, .onset, .duration, note_count    one voice on a timeline from 0; a rhythm motive's pitch is
 *                                                    MOTIVE_SKETCH_PITCH_UNKNOWN (see motive_pitch)
 *   length, pickup                                   where the last note ends; the part of a bar before the first barline
 *   bar, beat                                        the meter, read and set through motive_meter_of and motive_set_meter
 *   has_scale, tonic_pc, material, key_source, tonic spelling   the key, read and set through motive_key_of and motive_set_key
 *   chords, chord_count                              its own harmony (MotiveSketchChord)
 *   features, feature_count                          labelled runs of notes (MotiveSketchFeature)
 *   accompaniment                                    the part it plays: false the tune, true what goes under it
 *   form                                             MOTIVE_SKETCH_FORM_FULL, _RHYTHM or _CONTOUR
 *   tone_overrides, tone_override_count              the caller's own tone labels
 * A zero-initialized Motive is not a valid sketch (its bar is 0/0): make one with a reader, or set the meter, pickup
 * and length. A bar, beat, pickup, length or onset with a denominator of 0 is a time that overflowed (msk_bad).
 *
 * Not kept from before B6a: the per-note spelling of a note read from MusicXML (the sketch holds pitches) and the
 * hyperbar of the meter (the sketch holds a bar and a beat).
 */
typedef MotiveSketch Motive;

/* What the caller says about the motive. The readers need `knowledge`: options with none (or NULL options) are refused (MOTIVE_ERR_NULL). */
typedef struct {
    bool has_meter;
    PlanMeter meter;
    bool has_key;
    SpelledKey key;
    bool has_pickup;
    /* In whole notes; the CLI converts beats. */
    Rational pickup;
    /* The most bars the notes may fill, or 0 for no limit. The readers themselves set none: a line of any length up to
       MOTIVE_MAX_NOTES notes is read, and the commands that take a one-bar motive check it after. */
    size_t max_bars;
    /* Own harmony, features and role; each replaces what the input says when its has_ flag is set. The chords are
       checked against the length, the features against the note count. */
    bool has_harmony;
    MotiveSketchChord harmony[MOTIVE_MAX_CHORDS];
    size_t harmony_count;
    bool has_features;
    MotiveSketchFeature features[MOTIVE_MAX_FEATURES];
    size_t feature_count;
    bool has_role;
    bool accompaniment;
    /* The knowledge snapshot whose common-practice materials the readers make their keys from (the C major a degree list is read in,
       a key of a file or a JSON document, the key a motive's pitches settle on); required; borrowed, must outlive the motive. */
    const KnowledgeSnapshot *knowledge;
} MotiveOptions;

/*
 * The meter and key of a library motive sketch (analysis/motive_sketch.h), the only mappings between the sketch's
 * bar, beat and scale and the Composer's PlanMeter and SpelledKey. motive_meter_of is false for a bar and beat that
 * are not a meter of 1 to 64 beats over a unit of 1, 2, 4, 8 or 16; motive_key_of is false for a sketch with no scale.
 * motive_set_meter is false for a meter that is not one. motive_set_key spells the tonic as the key does; with source UNSPECIFIED it clears the scale.
 */
bool motive_meter_of(const MotiveSketch *sketch, PlanMeter *meter);
bool motive_set_meter(MotiveSketch *sketch, PlanMeter meter);
bool motive_key_of(const MotiveSketch *sketch, SpelledKey *key);
void motive_set_key(MotiveSketch *sketch, const SpelledKey *key, MotiveSketchKeySource source);

/*
 * The sounding pitch of note index: its pitch, or for a rhythm motive (pitch MOTIVE_SKETCH_PITCH_UNKNOWN) degree 1 of
 * its key in MIDI 60 to 71 (C major's without a key). The key and the meter of a motive as the Composer holds them:
 * C major without a scale (a motive with no key reads as C major), the meter of its bar and beat (4/4 when they are
 * not a meter). Built on motive_key_of and motive_meter_of.
 */
int motive_pitch(const Motive *motive, size_t index);
SpelledKey motive_key(const Motive *motive);
PlanMeter motive_meter(const Motive *motive);

/* A motive with no notes, no key and no harmony in the meter, with no pickup: the zero value is not a valid sketch. */
void motive_init(Motive *motive, PlanMeter meter);

/* The motive's notes as lane notes (unspelled, at their sounding pitch), for a melody lane span. out holds MOTIVE_MAX_NOTES. */
void motive_lane_notes(const Motive *motive, PlanNote *out);

/* The inverse: sets the motive's notes (count of them, up to MOTIVE_MAX_NOTES) from lane notes; the spelling is not kept. */
void motive_set_lane_notes(Motive *motive, const PlanNote *notes, size_t count);

/* Filled on failure. Pass NULL when the details are not wanted. */
typedef struct {
    /* Where the problem is: "token 3 (column 12)", "notes[2].duration.den", "at 3/8 (note 4)". Empty for the input as a whole. */
    char location[MOTIVE_ERROR_LOCATION_MAX];
    char message[MOTIVE_ERROR_MESSAGE_MAX];
} MotiveError;

typedef enum {
    MOTIVE_FORMAT_AUTO,
    MOTIVE_FORMAT_MIDI,
    MOTIVE_FORMAT_MUSICXML,
    MOTIVE_FORMAT_NOTES,
    MOTIVE_FORMAT_JSON,
    /* The last three are never chosen by motive_detect_format: they have to be asked for. */
    MOTIVE_FORMAT_DEGREES,
    MOTIVE_FORMAT_RHYTHM,
    MOTIVE_FORMAT_CONTOUR
} MotiveFormat;

/* "ok", "polyphonic" and so on. */
const char *motive_result_name(MotiveResult result);

/* Reads "auto", "midi", "musicxml", "notes", "json", "degrees", "rhythm" or "contour". False for any other text. */
bool motive_format_parse(const char *name, MotiveFormat *out);

/* Reads "full", "rhythm" or "contour". False for any other text. */
bool motive_form_parse(const char *name, MotiveSketchForm *out);
/* "full", "rhythm" or "contour". */
const char *motive_form_name(MotiveSketchForm form);

/*
 * What the bytes look like, never MOTIVE_FORMAT_AUTO: "MThd" is MIDI, a first
 * character of '<' (or a UTF-16 byte order mark) is MusicXML, '{' is JSON, and
 * anything else is a note list. A UTF-8 byte order mark and white space before
 * the first character are skipped.
 */
MotiveFormat motive_detect_format(const void *data, size_t size);

/*
 * A note list, as text:
 *
 *   D4:q F4:e A4:e D5:h
 *   r:e Bb3:e.~ Bb3:s C#4:q | D4:w
 *
 * Tokens are separated by white space. A token is a pitch, a colon and a
 * duration, with an optional tie mark at the end:
 *   - pitch: a letter A-G, up to two accidentals (# or b), and an octave, as
 *     in C4 (middle C, MIDI 60), F#3, Bb5 or C-1. "r" is a rest and has no
 *     octave.
 *   - duration: w (whole), h (half), q (quarter), e (eighth), s (sixteenth) or
 *     t (thirty-second), then up to two dots.
 *   - "~" ties the note to the next token, which must be the same pitch. The
 *     two are one note as long as both.
 * A "|" stands for a barline and is ignored. Notes follow one another from time
 * 0; there is no way to sound two at once. The text must end on a note.
 *
 * The meter comes from the options (a note list has none of its own).
 */
MotiveResult motive_from_notes_text(const char *text, const MotiveOptions *options, Motive *out, MotiveError *error);

/*
 * A degree list, as text: the same as a note list, but each pitch is a degree of the key's scale (natural minor in a
 * minor key):
 *
 *   1:q b3:e 5:e 1':h
 *
 * A pitch is an optional # or b, a degree 1 to 7, then octave marks, any number: ' up an octave, , down. Octave 0 is
 * the octave whose degree 1 is the tonic's pitch class in MIDI 60 to 71. "r:<duration>" is a rest, "~" ties and "|" is
 * ignored as in a note list. The key comes from the options; without one the pitches are C major's and the key stays
 * as the pitches settle it.
 */
MotiveResult motive_from_degrees_text(const char *text, const MotiveOptions *options, Motive *out, MotiveError *error);

/*
 * A rhythm, as text: a note list with no pitches.
 *
 *   x:q x:e x:e x:h
 *
 * Each note is "x" and a duration; "r" rests, "~" ties, dots and "|" are as in a note list. The motive is read with
 * form MOTIVE_SKETCH_FORM_RHYTHM and sounds every note on degree 1 of the key (C major's when the options give none).
 */
MotiveResult motive_from_rhythm_text(const char *text, const MotiveOptions *options, Motive *out, MotiveError *error);

/*
 * A contour, as text: ranks separated by white space, 0 the lowest, equal ranks the same height, no durations.
 *
 *   0 2 1 3
 *
 * The motive is read with form MOTIVE_SKETCH_FORM_CONTOUR and sounds rank r on degree r + 1 of the key (C major's when the
 * options give none), every note a quarter.
 */
MotiveResult motive_from_contour_text(const char *text, const MotiveOptions *options, Motive *out, MotiveError *error);

/*
 * JSON, in the plan format's vocabulary (library/docs/modules/plan-format.md, "Motive documents"):
 *
 *   {"meter": {"beats_per_bar": 4, "beat_unit": 4},
 *    "key": {"tonic_pitch_class": 2, "mode": "minor"},
 *    "notes": [{"midi_pitch": 62, "offset": {"num": 0, "den": 1}, "duration": {"num": 1, "den": 4}}]}
 *
 * "meter" and "key" are optional. Unknown fields are ignored. Own harmony, features and the role are optional too:
 *
 *   "harmony": "I V6@2 I@3",
 *   "features": [{"label": "a", "first": 0, "last": 2}],
 *   "role": "accompaniment"
 */
MotiveResult motive_from_json(const char *text, const MotiveOptions *options, Motive *out, MotiveError *error);

/* A Standard MIDI File (type 0 or 1) or an uncompressed score-partwise MusicXML document. */
MotiveResult motive_from_midi(const unsigned char *data, size_t size, const MotiveOptions *options, Motive *out,
                              MotiveError *error);

/* Any of the formats; MOTIVE_FORMAT_AUTO uses motive_detect_format. */
MotiveResult motive_load(const void *data, size_t size, MotiveFormat format, const MotiveOptions *options, Motive *out,
                         MotiveError *error);

/* The same meter, key, notes, harmony, features and role. */
bool motive_equal(const Motive *a, const Motive *b);

/*
 * The motive as text, each read back by its reader (motive_from_notes_text and so on) into the same notes. A rest
 * between notes, or before the first, is written as rests; a note whose length is not a plain or dotted value is
 * written as tied pieces. NULL on failure, and for a value that is not a sum of w to t; caller frees.
 *   notes:   "D4:q F4:e A4:e D5:h"
 *   degrees: "1:q b3:e 5:e 1':h", a raised degree as "#"; NULL when the motive has no key
 *   rhythm:  "x:q x:e x:e x:h"
 *   contour: "0 2 1 3", the rank of each note among the motive's distinct pitches
 */
char *motive_to_notes_text(const Motive *motive);
char *motive_to_degrees_text(const Motive *motive);
char *motive_to_rhythm_text(const Motive *motive);
char *motive_to_contour_text(const Motive *motive);

/*
 * One segment of a motive as a motive of its own: its notes from time 0 (no pickup), with the source's meter and key, the
 * base harmony chords that sound under it (onsets moved to the segment) and the tone roles of its notes. False for a
 * segment of fewer than two notes or one that does not lie in the source.
 */
bool motive_cut_segment(const Motive *source, const MotiveSketchFeature *segment, Motive *out);

/*
 * A join of 2 to MOTIVE_JOIN_PARTS_MAX motives' segments into one motive (R-808, K10's multi-source operation). Every part is a
 * full melodic motive in part 0's key and meter. A part is its whole motive or one segment of it (has_segment), moved by
 * `transpose` steps of its scale (-7 to 7, through the registry's tonal `transpose`); part k starts where part k-1's last note
 * ends: no rest, no overlap. The result has part 0's key, meter, material and pickup (a later part's pickup is dropped), the
 * notes in order (at most MOTIVE_MAX_NOTES), each part's chords moved to its start (at most MOTIVE_MAX_CHORDS) and tone roles
 * moved with their notes, one feature a part labelled a, b, c, d, and length the end of the last note.
 * *failed_part (may be NULL) is the part a refusal names: 0 for MOTIVE_JOIN_ERR_PARTS, _NOTES and _CHORDS.
 */
#define MOTIVE_JOIN_PARTS_MAX 4

typedef struct {
    const Motive *motive;
    bool has_segment;
    MotiveSketchFeature segment;
    int transpose;
} MotiveJoinPart;

typedef enum {
    MOTIVE_JOIN_OK = 0,
    MOTIVE_JOIN_ERR_NULL,
    MOTIVE_JOIN_ERR_PARTS,     /* fewer than 2 parts or more than MOTIVE_JOIN_PARTS_MAX */
    MOTIVE_JOIN_ERR_FORM,      /* a part that is not a full melodic motive */
    MOTIVE_JOIN_ERR_KEY,       /* a part in another key than part 0 */
    MOTIVE_JOIN_ERR_SEGMENT,   /* a segment of fewer than 2 notes or one outside its motive */
    MOTIVE_JOIN_ERR_TRANSPOSE, /* transpose outside -7 to 7, or one the registry refused */
    MOTIVE_JOIN_ERR_NOTES,     /* more than MOTIVE_MAX_NOTES notes */
    MOTIVE_JOIN_ERR_CHORDS,    /* more than MOTIVE_MAX_CHORDS chords */
    MOTIVE_JOIN_ERR_TIME       /* a part in another meter than part 0 (or a time that overflowed) */
} MotiveJoinResult;

MotiveJoinResult motive_join(const MotiveJoinPart *parts, size_t count, Motive *out, size_t *failed_part);

/* "ok", "parts", "form", "key", "segment", "transpose", "notes", "chords", "time". */
const char *motive_join_result_name(MotiveJoinResult result);

/*
 * The same degrees, rhythm and pickup in another key: each note keeps its step of the source key's scale and its
 * alteration, and sounds on that step of the new key's scale with degree 1 in octave 0 (MIDI 60 to 71 for the tonic's
 * pitch class). The result is marked MOTIVE_SKETCH_KEY_GIVEN. The mode may differ; the steps are counted in the new mode's
 * scale. Rhythm and contour forms sound as their readers place them (every note on degree 1; rank r on degree r + 1).
 * False, with *out untouched, for a source with no key, a note that leaves MIDI 0 to 127, or NULL arguments.
 * out may be the source.
 */
bool motive_in_key(const Motive *source, const SpelledKey *key, Motive *out);

/*
 * Own harmony as text: chords separated by white space, each a Roman numeral and an optional onset.
 *
 *   I V6@2 I@3
 *
 * A chord is an optional b or # (a lowered or raised root), an upper case numeral I to VII, a figure (none for a triad
 * in root position, 6, 64; 7, 65, 43 or 42 for a seventh chord) and "@" with the onset in beats of the meter's beat
 * unit from the start of the motive, a whole number or a fraction as in @1/2. The first chord needs no onset (it is at
 * 0); the others do, and the onsets rise. At most MOTIVE_MAX_CHORDS chords; text with no chord is zero chords.
 * Whether the chords fall inside the motive is checked when the motive is read.
 */
MotiveResult motive_harmony_parse(const char *text, const PlanMeter *meter, MotiveSketchChord *out, size_t *count,
                                  MotiveError *error);

/*
 * As motive_harmony_parse, and a chord may take a color suffix after its numeral (R-727): "IVadd9@2", "I69", "Vq4". The suffix names the
 * snapshot's type for a major triad (add9, add6, 69, 9, maj9, quartal three or four); the chord sounds its own third and fifth and the
 * type's other members (sus2 and sus4 have no third: the fifth is the only own member). A suffix with no snapshot (knowledge NULL, or the plain
 * form) is refused. A colored chord is in root position.
 *
 * A numeral the upper-case form above does not read is read with the library grammar (R-744): a lower-case numeral (a minor triad), a mark
 * (o, +, the o-slash, M or maj7), or an applied chord (V7/V, viio7/V). The chord then holds quality_given and quality, and has_target with the
 * target's degree and alteration. Text neither reads is refused as before.
 */
MotiveResult motive_harmony_parse_in(const KnowledgeSnapshot *knowledge, const char *text, const PlanMeter *meter, MotiveSketchChord *out,
                                     size_t *count, MotiveError *error);
/* The type a color suffix names on a major triad (R-727), in the snapshot; false for a suffix that names none or a NULL snapshot. */
bool motive_color_type(const KnowledgeSnapshot *knowledge, const char *suffix, const ChordType **type);

/* The most characters of a chord's numeral with its NUL ("bVII65", "#IV43"). */
#define MOTIVE_CHORD_NUMERAL_MAX 24

/* A chord as the numeral motive_harmony_parse reads, without its onset ("V65", "bVII7"). False for a chord that has none. */
bool motive_chord_numeral(const MotiveSketchChord *chord, char *out, size_t size);

/* The motive's own harmony as text, in the form motive_harmony_parse reads ("" when it has none); NULL on failure. */
char *motive_harmony_to_text(const Motive *motive);

/* A feature as "label:first-last" or "label:index", as in "a:0-2". The label is 1 to 8 characters. */
MotiveResult motive_feature_parse(const char *text, MotiveSketchFeature *out, MotiveError *error);

/* Reads "melodic" or "accompaniment". False for any other text. */
bool motive_role_parse(const char *name, bool *accompaniment);
/* "melodic" (false) or "accompaniment" (true). */
const char *motive_role_name(bool accompaniment);

/*
 * Attaches the motive to the plan as Given material: a motive node under
 * parent (a subphrase or an idea) whose span starts at start and is as long as
 * the motive, with a melody lane span of the motive's notes. Both the node and
 * the span are Given. The meter and key are not written to the plan's lanes;
 * the plan's own meter and key lanes say what the music is in.
 *
 * Nothing is added on failure. Errors are the plan's: PLAN_ERR_NOT_FOUND for an
 * unknown parent, PLAN_ERR_BAD_KIND when parent cannot hold a motive,
 * PLAN_ERR_BAD_SPAN when the span is not inside the parent's,
 * PLAN_ERR_LANE_OVERLAP when the melody lane is taken there, and
 * PLAN_ERR_BAD_PAYLOAD for a motive that is not valid. name may be NULL.
 * out_node and out_span may be NULL.
 */
PlanResult motive_attach(Plan *plan, NodeId parent, Rational start, const Motive *motive, const char *name,
                         NodeId *out_node, LaneSpanId *out_span);

/*
 * motive_attach with a SOURCE constraint (constraint.h) on the motive node: where the motive was taken from in a
 * corpus (corpus_seed.h). It is added before the node becomes Given, which is the only time it can be. source may be
 * NULL, which is motive_attach.
 */
PlanResult motive_attach_sourced(Plan *plan, NodeId parent, Rational start, const Motive *motive, const char *name,
                                 const PlanSource *source, NodeId *out_node, LaneSpanId *out_span);

#endif
