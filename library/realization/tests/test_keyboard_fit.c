#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "realization/keyboard_fit.h"
#include "realization/line.h"
#include "realization/movement.h"
#include "realization/performer_part.h"
#include "realization/piano_reduction.h"
#include "realization/playability.h"

/*
 * The hand fit (R-831): lines scored to a two-staff piano part by the piano reduction (the instrument built here: range 21 to 108, a
 * hand of 12 semitones and 5 notes, crossing allowed). A bass blocking a figure is cut, unless a pedal holds it; a block chord over a
 * low bass goes to the right hand; a chord tone that fits neither hand moves an octave; the melody and the bass on one key leave one
 * note; an instrument without keyboard fields changes nothing; a second fit changes nothing.
 */

static Instrument piano(bool keyboard) {
    Instrument made = {0};
    made.id = "test.instrument.piano";
    made.name = "Piano";
    made.family = "keyboard";
    made.staff_count = 2;
    made.clefs[0] = INSTRUMENT_CLEF_TREBLE;
    made.clefs[1] = INSTRUMENT_CLEF_BASS;
    made.lowest = 21;
    made.highest = 108;
    made.has_range = true;
    made.sustain_pedal = true;
    made.has_keyboard = keyboard;
    made.hand_span = 12;
    made.notes_per_hand = 5;
    made.hand_crossing = true;
    return made;
}

/* A line of notes: `spec` rows of {onset numerator, onset denominator, duration numerator, duration denominator, midi}. */
typedef struct {
    long long on_n, on_d, dur_n, dur_d;
    int midi;
} Row;

static void add_line(Movement *m, const char *id, LineRole role, const char *prefix, const Row *rows, size_t count) {
    Line *line = NULL;
    assert(line_create(id, role, NULL, &line) == REALIZATION_OK);
    for (size_t i = 0; i < count; i++) {
        LineNote note;
        memset(&note, 0, sizeof(note));
        snprintf(note.id, sizeof(note.id), "%s%zu", prefix, i + 1);
        assert(musical_time_make(rows[i].on_n, rows[i].on_d, &note.onset) == MUSICAL_TIME_OK);
        assert(duration_make(rows[i].dur_n, rows[i].dur_d, &note.duration) == DURATION_OK);
        note.midi = rows[i].midi;
        assert(line_add_note(line, &note) == REALIZATION_OK);
    }
    assert(movement_add_line(m, line) == REALIZATION_OK);
}

static Movement *scored(const Row *melody, size_t melodies, const Row *bass, size_t basses, const Row *inner, size_t inners,
                        const Instrument *instrument) {
    Movement *m = NULL;
    assert(movement_create("m1", NULL, &m) == REALIZATION_OK);
    add_line(m, "melody", LINE_ROLE_MELODY, "m", melody, melodies);
    add_line(m, "bass", LINE_ROLE_BASS, "b", bass, basses);
    if (inners > 0) {
        add_line(m, "inner-1", LINE_ROLE_ACCOMPANIMENT, "i", inner, inners);
    }
    assert(movement_reduce_to_piano(m, instrument, "r1") == REALIZATION_OK);
    return m;
}

static const PerformerNote *by_source(const PerformerPart *part, const char *source) {
    for (size_t i = 0; i < performer_part_note_count(part); i++) {
        const PerformerNote *note = performer_part_note_at(part, i);
        if (note->derivation.source_count > 0 && strcmp(note->derivation.sources[0], source) == 0) {
            return note;
        }
    }
    return NULL;
}

static size_t findings(Movement *m, const PerformerPart *part, const Instrument *instrument) {
    size_t count = 0;
    assert(playability_check(m, part, instrument, NULL, 0, &count) == REALIZATION_OK);
    return count;
}

static void pedal(PerformerPart *part, long long from, long long to) {
    PedalMarking marking;
    assert(musical_time_make(from, 1, &marking.span.start) == MUSICAL_TIME_OK);
    assert(musical_time_make(to, 1, &marking.span.end) == MUSICAL_TIME_OK);
    marking.kind = PEDAL_SUSTAIN;
    assert(performer_part_add_pedal(part, &marking) == REALIZATION_OK);
}

static bool same_report(const KeyboardFitReport *a, size_t swapped, size_t cut, size_t moved, size_t dropped, size_t unison, size_t left) {
    return a->swapped == swapped && a->cut == cut && a->moved == moved && a->dropped == dropped && a->unison == unison && a->left == left;
}

static const Row MELODY[] = {{0, 1, 1, 4, 72}, {1, 4, 1, 4, 76}, {1, 2, 1, 2, 79}};
static const Row BASS[] = {{0, 1, 1, 1, 48}};
static const Row ALBERTI[] = {{0, 1, 1, 8, 55}, {1, 8, 1, 8, 62}, {1, 4, 1, 8, 59}, {3, 8, 1, 8, 62}};

/* A C3 whole note under an Alberti figure that reaches D4: the left hand would span 14, so the bass is cut where it blocks. */
static void test_bass_cut(void) {
    Instrument keys = piano(true);
    Movement *m = scored(MELODY, 3, BASS, 1, ALBERTI, 4, &keys);
    PerformerPart *part = movement_part_named(m, "piano");
    assert(performer_part_note_count(part) == 8 && findings(m, part, &keys) == 2);
    KeyboardFitReport report;
    assert(keyboard_fit(m, part, &keys, &report) == REALIZATION_OK);
    assert(same_report(&report, 0, 1, 0, 0, 0, 0));
    assert(performer_part_note_count(part) == 8 && findings(m, part, &keys) == 0);
    const PerformerNote *bass = by_source(part, "b1");
    assert(bass->midi == 48 && bass->staff == 2 && rational_equals(bass->duration.value, rational_ratio(1, 8)));
    assert(strcmp(bass->derivation.operation, "keyboard") == 0 && strcmp(bass->derivation.sources[0], "b1") == 0);
    assert(strcmp(bass->derivation.run, "r1") == 0);
    for (int i = 1; i <= 3; i++) {
        char id[8];
        snprintf(id, sizeof(id), "m%d", i);
        const PerformerNote *melody = by_source(part, id);
        assert(melody->staff == 1 && melody->midi == MELODY[i - 1].midi && strcmp(melody->derivation.operation, "score") == 0);
    }
    assert(strcmp(by_source(part, "i2")->derivation.operation, "score") == 0);

    /* a second fit changes nothing */
    assert(keyboard_fit(m, part, &keys, &report) == REALIZATION_OK && same_report(&report, 0, 0, 0, 0, 0, 0));
    assert(findings(m, part, &keys) == 0 && rational_equals(by_source(part, "b1")->duration.value, rational_ratio(1, 8)));
    movement_destroy(m);

    /* a sustain pedal over the bar holds the bass, so the hand is free and nothing is cut */
    m = scored(MELODY, 3, BASS, 1, ALBERTI, 4, &keys);
    part = movement_part_named(m, "piano");
    pedal(part, 0, 1);
    assert(findings(m, part, &keys) == 0);
    assert(keyboard_fit(m, part, &keys, &report) == REALIZATION_OK && same_report(&report, 0, 0, 0, 0, 0, 0));
    assert(rational_equals(by_source(part, "b1")->duration.value, rational_ratio(1, 1)));
    assert(strcmp(by_source(part, "b1")->derivation.operation, "score") == 0);
    movement_destroy(m);
}

/* A block chord E3 G3 C4 over a C2 bass, under a melody E4: the left hand cannot reach, so the chord goes to the right hand. */
static void test_chord_swapped(void) {
    Instrument keys = piano(true);
    const Row melody[] = {{0, 1, 1, 1, 64}};
    const Row bass[] = {{0, 1, 1, 1, 36}};
    const Row chord[] = {{0, 1, 1, 1, 52}, {0, 1, 1, 1, 55}, {0, 1, 1, 1, 60}};
    Movement *m = scored(melody, 1, bass, 1, chord, 3, &keys);
    PerformerPart *part = movement_part_named(m, "piano");
    assert(findings(m, part, &keys) == 1);
    KeyboardFitReport report;
    assert(keyboard_fit(m, part, &keys, &report) == REALIZATION_OK);
    assert(same_report(&report, 3, 0, 0, 0, 0, 0));
    assert(findings(m, part, &keys) == 0);
    for (int i = 1; i <= 3; i++) {
        char id[8];
        snprintf(id, sizeof(id), "i%d", i);
        const PerformerNote *note = by_source(part, id);
        assert(note->staff == 1 && strcmp(note->derivation.operation, "keyboard") == 0);
    }
    assert(by_source(part, "b1")->staff == 2 && by_source(part, "m1")->staff == 1);
    movement_destroy(m);
}

/* An E3 between a C2 bass and a C6 melody fits neither hand: it moves down an octave. */
static void test_moved(void) {
    Instrument keys = piano(true);
    const Row melody[] = {{0, 1, 1, 1, 84}};
    const Row bass[] = {{0, 1, 1, 1, 36}};
    const Row tone[] = {{0, 1, 1, 1, 52}};
    Movement *m = scored(melody, 1, bass, 1, tone, 1, &keys);
    PerformerPart *part = movement_part_named(m, "piano");
    KeyboardFitReport report;
    assert(keyboard_fit(m, part, &keys, &report) == REALIZATION_OK);
    assert(same_report(&report, 0, 0, 1, 0, 0, 0));
    const PerformerNote *note = by_source(part, "i1");
    assert(note->midi == 40 && note->staff == 2 && strcmp(note->derivation.operation, "keyboard") == 0);
    assert(findings(m, part, &keys) == 0);
    movement_destroy(m);
}

/* The melody and the bass on C4 at once: one key, one note, and the melody's stays. */
static void test_unison(void) {
    Instrument keys = piano(true);
    const Row melody[] = {{0, 1, 1, 1, 60}};
    const Row bass[] = {{0, 1, 1, 1, 60}};
    Movement *m = scored(melody, 1, bass, 1, NULL, 0, &keys);
    PerformerPart *part = movement_part_named(m, "piano");
    assert(performer_part_note_count(part) == 2 && findings(m, part, &keys) == 1);
    KeyboardFitReport report;
    assert(keyboard_fit(m, part, &keys, &report) == REALIZATION_OK);
    assert(same_report(&report, 0, 0, 0, 0, 1, 0));
    assert(performer_part_note_count(part) == 1 && by_source(part, "m1") != NULL && by_source(part, "b1") == NULL);
    assert(findings(m, part, &keys) == 0);
    movement_destroy(m);
}

/* An instrument without keyboard fields, a part of one staff and a percussion part change nothing; the refusals. */
static void test_untouched(void) {
    Instrument plain = piano(false);
    Instrument keys = piano(true);
    Movement *m = scored(MELODY, 3, BASS, 1, ALBERTI, 4, &plain);
    PerformerPart *part = movement_part_named(m, "piano");
    KeyboardFitReport report;
    memset(&report, 0xff, sizeof(report));
    assert(keyboard_fit(m, part, &plain, &report) == REALIZATION_OK && same_report(&report, 0, 0, 0, 0, 0, 0));
    assert(performer_part_note_count(part) == 8 && rational_equals(by_source(part, "b1")->duration.value, rational_ratio(1, 1)));
    assert(strcmp(by_source(part, "b1")->derivation.operation, "score") == 0);
    assert(performer_part_set_percussion(part, true) == REALIZATION_OK);
    assert(keyboard_fit(m, part, &keys, NULL) == REALIZATION_OK);
    assert(rational_equals(by_source(part, "b1")->duration.value, rational_ratio(1, 1)));
    assert(keyboard_fit(NULL, part, &keys, &report) == REALIZATION_ERR_NULL);
    assert(keyboard_fit(m, NULL, &keys, &report) == REALIZATION_ERR_NULL);
    assert(keyboard_fit(m, part, NULL, &report) == REALIZATION_ERR_NULL);
    movement_destroy(m);

    PerformerPart *one = NULL;
    assert(performer_part_create("solo", "test.instrument.piano", "Piano", 1, 1, 1, 0, &one) == REALIZATION_OK);
    Movement *empty = NULL;
    assert(movement_create("m2", NULL, &empty) == REALIZATION_OK);
    assert(keyboard_fit(empty, one, &keys, &report) == REALIZATION_OK && same_report(&report, 0, 0, 0, 0, 0, 0));
    performer_part_destroy(one);
    movement_destroy(empty);
}

int main(void) {
    test_bass_cut();
    test_chord_swapped();
    test_moved();
    test_unison();
    test_untouched();
    puts("realization_keyboard_fit: all tests passed");
    return 0;
}
