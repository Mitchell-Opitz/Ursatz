#ifndef URSATZ_THEORY_KNOWLEDGE_INSTRUMENT_H
#define URSATZ_THEORY_KNOWLEDGE_INSTRUMENT_H

#include <stdbool.h>
#include <stddef.h>

/*
 * K12 instrument and ensemble template (target architecture 5.2, R-603): what a performer part needs to know about an instrument,
 * and a named set of instrument slots. The `instrument` kind has two subtypes, `instrument` and `ensemble`. An Instrument holds the
 * family, the transposition (sounding minus written, in semitones), the default clef of each staff (so `staff_count` is the
 * number of clefs), the sounding range in MIDI numbers, an optional comfortable range, the General MIDI program (numbered from 0)
 * whether it has a sustain pedal and, for a keyboard, the hand model (R-828). An EnsembleTemplate lists slots; each names its instrument by id, a part name and the number
 * of players. A snapshot owns both; the strings and the slots live as long as the snapshot.
 */
typedef enum {
    INSTRUMENT_CLEF_TREBLE,
    INSTRUMENT_CLEF_BASS,
    INSTRUMENT_CLEF_ALTO,
    INSTRUMENT_CLEF_TENOR,
    INSTRUMENT_CLEF_PERCUSSION
} InstrumentClef;

#define INSTRUMENT_STAVES_MAX 4

typedef struct {
    const char *id;
    const char *name;
    const char *family;
    int transposition;
    int staff_count;
    InstrumentClef clefs[INSTRUMENT_STAVES_MAX];
    int lowest;
    int highest;
    bool has_comfortable_range;
    int comfortable_lowest;
    int comfortable_highest;
    int general_midi_program;
    bool sustain_pedal;
    bool has_range;  /* false for a General MIDI instrument entry (R-817): no sounding range is kept, `lowest` and `highest` are 0 and 127 */
    bool percussion; /* a drum kit: its notes are General MIDI percussion keys on channel 10 (R-816) */
    bool has_keyboard;    /* a keyboard instrument with a hand model (R-828): the next three fields are set */
    int hand_span;        /* the widest span of one hand, in semitones (5 to 24) */
    int notes_per_hand;   /* the most notes one hand plays at once (1 to 10) */
    bool hand_crossing;   /* whether one hand may cross over the other */
} Instrument;

#define ENSEMBLE_SLOT_ROLES_MAX 12

typedef struct {
    const char *instrument; /* the id of an instrument entry */
    const char *name;
    int players;
    const char *roles[ENSEMBLE_SLOT_ROLES_MAX]; /* the line roles the slot plays (R-819), by name; role_count 0 when the slot lists none */
    size_t role_count;
} EnsembleSlot;

typedef struct {
    const char *id;
    const char *name;
    const EnsembleSlot *slots;
    size_t slot_count;
} EnsembleTemplate;

/* True when `midi` lies from the instrument's lowest to its highest sounding note, both included; true for any MIDI number 0 to 127 when
   the entry keeps no range (has_range false). False for a NULL instrument. */
bool instrument_in_range(const Instrument *instrument, int midi);

#endif
