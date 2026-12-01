#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "io/movement_export.h"
#include "model/time/duration.h"
#include "model/time/musical_time.h"
#include "realization/movement.h"
#include "realization/performer_part.h"

/*
 * Percussion parts in MusicXML (R-816): a movement with a piano part and a percussion part playing keys 36, 38 and 42 writes two
 * score parts; the drum part lists one score instrument and one midi instrument a key (channel 10, the key plus 1 as
 * <midi-unpitched>), the percussion clef and no key signature, every note unpitched at the written position of its key with the
 * notehead of the table, each note naming its instrument, and no <pitch>; the piano part is written as before.
 */

static MusicalTime at(long long n, long long d) {
    MusicalTime t;
    assert(musical_time_make(n, d, &t) == MUSICAL_TIME_OK);
    return t;
}

static Duration length(long long n, long long d) {
    Duration v;
    assert(duration_make(n, d, &v) == DURATION_OK);
    return v;
}

static void add_note(PerformerPart *part, const char *id, long long sixteenth, int midi, int voice, PitchLetter letter) {
    PerformerNote note;
    memset(&note, 0, sizeof(note));
    strcpy(note.id, id);
    note.onset = at(sixteenth, 16);
    note.duration = length(1, 16);
    note.midi = midi;
    note.spelled = true;
    note.letter = letter;
    note.staff = 1;
    note.voice = voice;
    assert(performer_part_add_note(part, &note) == REALIZATION_OK);
}

static size_t count_of(const char *haystack, const char *needle) {
    size_t n = 0;
    for (const char *at_ = strstr(haystack, needle); at_ != NULL; at_ = strstr(at_ + strlen(needle), needle)) {
        n++;
    }
    return n;
}

static Movement *band_movement(int drum_key_outside) {
    Movement *m = NULL;
    assert(movement_create("m1", "Beat", &m) == REALIZATION_OK);
    PerformerPart *piano = NULL;
    assert(performer_part_create("piano", "omt.instrument.piano", "Piano", 1, 1, 1, 0, &piano) == REALIZATION_OK);
    add_note(piano, "p1", 0, 72, 1, PITCH_LETTER_C);
    add_note(piano, "p2", 4, 74, 1, PITCH_LETTER_D);
    PerformerPart *drums = NULL;
    assert(performer_part_create("drums", "general-midi.instrument.percussion", "Drums", 1, 1, 1, 0, &drums) == REALIZATION_OK);
    assert(performer_part_set_percussion(drums, true) == REALIZATION_OK);
    add_note(drums, "d1", 0, 36, 1, PITCH_LETTER_C);
    add_note(drums, "d2", 0, 42, 2, PITCH_LETTER_C);
    add_note(drums, "d3", 4, 38, 1, PITCH_LETTER_C);
    add_note(drums, "d4", 4, 42, 2, PITCH_LETTER_C);
    if (drum_key_outside) {
        add_note(drums, "d5", 8, drum_key_outside, 1, PITCH_LETTER_C);
    }
    assert(movement_add_part(m, piano) == REALIZATION_OK && movement_add_part(m, drums) == REALIZATION_OK);
    return m;
}

static void test_drum_part(void) {
    Movement *m = band_movement(0);
    char *xml = NULL;
    char message[128];
    assert(movement_export_musicxml(NULL, m, &xml, message, sizeof(message)) == MOVEMENT_EXPORT_OK && message[0] == '\0');
    assert(count_of(xml, "<score-part id=\"") == 2 && count_of(xml, "<part id=\"") == 2);
    const char *drum_list = strstr(xml, "<score-part id=\"drums\">");
    const char *piano_list = strstr(xml, "<score-part id=\"piano\">");
    assert(drum_list != NULL && piano_list != NULL);
    /* one instrument a key played, in key order: the score instruments, then the midi instruments */
    assert(strstr(drum_list, "<score-instrument id=\"drums-I36\">") != NULL && strstr(drum_list, "<instrument-name>Bass Drum 1</instrument-name>") != NULL);
    const char *i36 = strstr(drum_list, "<score-instrument id=\"drums-I36\">");
    const char *i38 = strstr(drum_list, "<score-instrument id=\"drums-I38\">");
    const char *i42 = strstr(drum_list, "<score-instrument id=\"drums-I42\">");
    const char *first_midi = strstr(drum_list, "<midi-instrument id=\"drums-I36\">");
    assert(i36 != NULL && i38 > i36 && i42 > i38 && first_midi > i42);
    assert(strstr(drum_list, "<score-instrument id=\"drums-I37\">") == NULL && strstr(drum_list, "<score-instrument id=\"drums-I35\">") == NULL);
    assert(strstr(drum_list, "<midi-channel>10</midi-channel>") != NULL && strstr(drum_list, "<midi-program>1</midi-program>") != NULL);
    assert(strstr(drum_list, "<midi-unpitched>37</midi-unpitched>") != NULL && strstr(drum_list, "<midi-unpitched>39</midi-unpitched>") != NULL &&
           strstr(drum_list, "<midi-unpitched>43</midi-unpitched>") != NULL);
    assert(count_of(xml, "<midi-channel>10</midi-channel>") == 3);

    const char *drum_part = strstr(xml, "<part id=\"drums\">");
    assert(drum_part != NULL);
    assert(strstr(drum_part, "<sign>percussion</sign>") != NULL && strstr(drum_part, "<line>2</line>") != NULL);
    assert(strstr(drum_part, "<fifths>") == NULL && strstr(drum_part, "<pitch>") == NULL && strstr(drum_part, "<accidental>") == NULL);
    const char *kick = strstr(drum_part, "<display-step>F</display-step>");
    assert(kick != NULL && strstr(kick, "<display-octave>4</display-octave>") != NULL);
    assert(count_of(drum_part, "<unpitched>") == 4 && count_of(drum_part, "<instrument id=\"drums-I42\"/>") == 2);
    assert(strstr(drum_part, "<instrument id=\"drums-I36\"/>") != NULL && strstr(drum_part, "<instrument id=\"drums-I38\"/>") != NULL);
    /* the hat is an x notehead at G5; the kick and the snare are normal heads (no member) */
    assert(count_of(drum_part, "<notehead>x</notehead>") == 2 && count_of(drum_part, "<notehead>") == 2);
    assert(strstr(drum_part, "<display-step>G</display-step>") != NULL && strstr(drum_part, "<display-step>C</display-step>") != NULL);
    /* the instrument is named before the voice, as the schema orders a note */
    const char *hat_instrument = strstr(drum_part, "<instrument id=\"drums-I42\"/>");
    assert(hat_instrument != NULL && strstr(hat_instrument, "<voice>") != NULL && strstr(hat_instrument, "<voice>") < strstr(hat_instrument, "<notehead>x</notehead>"));

    /* the piano part is written as before: pitched, treble clef, no instrument member in its notes */
    const char *piano_part = strstr(xml, "<part id=\"piano\">");
    assert(piano_part != NULL && piano_part < drum_part);
    char saved = *drum_part;
    *(char *)drum_part = '\0';
    assert(strstr(piano_part, "<pitch>") != NULL && strstr(piano_part, "<sign>G</sign>") != NULL && strstr(piano_part, "<unpitched>") == NULL &&
           strstr(piano_part, "<instrument id=") == NULL && strstr(piano_part, "<sign>percussion</sign>") == NULL);
    *(char *)drum_part = saved;
    free(xml);
    movement_destroy(m);
}

static void test_key_outside_the_map(void) {
    Movement *m = band_movement(30);
    char *xml = NULL;
    char message[128];
    assert(movement_export_musicxml(NULL, m, &xml, message, sizeof(message)) != MOVEMENT_EXPORT_OK && xml == NULL);
    movement_destroy(m);
}

int main(void) {
    test_drum_part();
    test_key_outside_the_map();
    printf("test_musicxml_percussion: all tests passed\n");
    return 0;
}
