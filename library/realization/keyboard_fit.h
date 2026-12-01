#ifndef URSATZ_REALIZATION_KEYBOARD_FIT_H
#define URSATZ_REALIZATION_KEYBOARD_FIT_H

#include <stddef.h>

#include "realization/movement.h"
#include "realization/performer_part.h"
#include "realization/realization.h"
#include "theory/knowledge/instrument.h"

/*
 * The hand fit of a keyboard part (R-831, target architecture 4.8): a piano reduction gives a whole line one staff, so a bass and the
 * chord or figure above it can reach two octaves in one hand. The fit moves, cuts or removes the notes a hand cannot play, so the
 * part passes the playability check (playability.h) without a finding.
 *
 * It works onset by onset in time order on a part whose instrument has keyboard fields and two staves (a staff is a hand: 1 right,
 * 2 left). A note's line role is that of the line its first derivation source names; a note with no source, or one no line holds, is
 * an accompaniment note. At an onset the rules are:
 *  0. one key, one note: notes struck together on one key keep the melody's, else the bass's, else the first one; a struck note on a
 *     key an earlier note still sounds cuts that earlier note at the onset, unless it is the melody's, when the struck note leaves.
 *  1. the notes in order melody, bass, then the rest from the highest pitch. A melody note is the right hand's and a bass note the
 *     left hand's; when it does not fit there, the earlier notes of other lines that hand still holds are cut at its onset.
 *  2. any other note takes the first of: its staff, its staff after cutting the notes the hand holds there (never melody notes), the
 *     other staff, the other staff after cutting. A hand takes a note when its position with the note spans at most the hand span,
 *     holds at most the notes per hand, the pitch is in neither hand's position and the left hand's highest note stays at or below
 *     the right hand's lowest. The position is the one of the playability check: the sustain pedal markings of the part free a held note.
 *  3. an accompaniment, chords or pad note that fits nowhere moves by -12, +12, -24 or +24, the first pitch in the instrument's range
 *     above the lowest bass note and below the highest melody note sounding then that its staff, else the other, takes.
 *  4. else it leaves the part when its pitch class sounds then, else it stays and the check reports it.
 * A cut ends the note at the onset; a move changes the note's `midi` and keeps its written name; a changed note keeps its id and its
 * derivation sources and run, and its derivation operation becomes `keyboard`; a note that leaves is removed. The notes keep their order.
 */

typedef struct {
    size_t swapped; /* notes that took the other staff */
    size_t cut;     /* notes that took their staff or the other after cutting held notes, and held notes cut for a melody or bass note */
    size_t moved;   /* notes moved by an octave or two */
    size_t dropped; /* notes that left on a pitch class that sounds */
    size_t unison;  /* notes that left or were cut by the one-key rule */
    size_t left;    /* notes that fit nowhere and stayed */
} KeyboardFitReport;

/*
 * Fits `part` of `movement` for `instrument`. `report` may be NULL. Nothing changes and the result is REALIZATION_OK when the
 * instrument has no keyboard fields, the part has not two staves or is a percussion part. REALIZATION_ERR_NULL for no movement, part
 * or instrument; REALIZATION_ERR_BAD_VALUE when a time does not fit the arithmetic; REALIZATION_ERR_ALLOC (the part is then unchanged).
 */
RealizationResult keyboard_fit(Movement *movement, PerformerPart *part, const Instrument *instrument, KeyboardFitReport *report);

#endif
