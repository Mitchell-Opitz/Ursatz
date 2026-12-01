#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "realization/movement.h"
#include "realization/performer_part.h"
#include "realization/playability.h"

/*
 * The playability check (R-830): a two-staff piano part in 4/4, the instrument built here (range 21 to 108, a hand of 12 semitones
 * and 5 notes, no crossing). A left-hand stretch, the same under a pedal marking, a crowded right hand, crossing, a shared key, a
 * note out of range, a melody with a bass a tenth apart, the findings kept to `max`, a part of one staff, the bar and beat from a
 * meter map or none, a percussion part and the refusals.
 */

static Instrument piano(bool crossing) {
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
    made.has_keyboard = true;
    made.hand_span = 12;
    made.notes_per_hand = 5;
    made.hand_crossing = crossing;
    return made;
}

static PerformerPart *part_of(int staves) {
    PerformerPart *part = NULL;
    assert(performer_part_create("piano", "test.instrument.piano", "Piano", 1, 1, staves, 0, &part) == REALIZATION_OK);
    return part;
}

static int note_number = 0;

/* A note at on_n/on_d whole notes for dur_n/dur_d, on a key and a staff (the voice is the staff). */
static void add(PerformerPart *part, long long on_n, long long on_d, long long dur_n, long long dur_d, int midi, int staff) {
    PerformerNote note;
    memset(&note, 0, sizeof(note));
    snprintf(note.id, sizeof(note.id), "n%d", ++note_number);
    assert(musical_time_make(on_n, on_d, &note.onset) == MUSICAL_TIME_OK);
    assert(duration_make(dur_n, dur_d, &note.duration) == DURATION_OK);
    note.midi = midi;
    note.staff = staff;
    note.voice = staff;
    assert(performer_part_add_note(part, &note) == REALIZATION_OK);
}

static void pedal(PerformerPart *part, long long from, long long to) {
    PedalMarking marking;
    assert(musical_time_make(from, 1, &marking.span.start) == MUSICAL_TIME_OK);
    assert(musical_time_make(to, 1, &marking.span.end) == MUSICAL_TIME_OK);
    marking.kind = PEDAL_SUSTAIN;
    assert(performer_part_add_pedal(part, &marking) == REALIZATION_OK);
}

static Movement *movement(bool with_meter_map) {
    Movement *m = NULL;
    assert(movement_create("m1", NULL, &m) == REALIZATION_OK);
    if (with_meter_map) {
        EntityID *id = NULL;
        MeterMap *map = NULL;
        assert(entity_id_create("meter-1", &id) == ENTITY_ID_OK);
        assert(meter_map_create_defaulted(id, &map) == METER_MAP_OK);
        assert(movement_set_meter_map(m, map) == REALIZATION_OK);
    }
    return m;
}

static bool beat_is(const PlayabilityFinding *finding, long long num, long long den) {
    return rational_equals(finding->beat, rational_ratio(num, den));
}

static size_t check(const PerformerPart *part, const Instrument *instrument, PlayabilityFinding *out, size_t max) {
    Movement *m = movement(true);
    size_t count = 99;
    assert(playability_check(m, part, instrument, out, max, &count) == REALIZATION_OK);
    movement_destroy(m);
    return count;
}

/* A left-hand C3 whole note under an E4 struck on beat 3: the left hand spans 16 semitones. A pedal from 0 to 1 holds the C3, so none. */
static void test_stretch(void) {
    Instrument keys = piano(false);
    PlayabilityFinding found[8];
    PerformerPart *part = part_of(2);
    add(part, 0, 1, 1, 1, 48, 2);
    add(part, 1, 2, 1, 4, 64, 2);
    assert(check(part, &keys, found, 8) == 1);
    assert(found[0].rule == PLAYABILITY_HAND_STRETCH && found[0].staff == 2 && found[0].value == 16 && found[0].limit == 12);
    assert(found[0].bar == 1 && beat_is(&found[0], 3, 1) && found[0].midi == 0 && found[0].count == 0);
    assert(rational_equals(found[0].at.value, rational_ratio(1, 2)));
    assert(strcmp(playability_rule_code(found[0].rule), "hand_stretch") == 0);
    performer_part_destroy(part);

    part = part_of(2);
    add(part, 0, 1, 1, 1, 48, 2);
    add(part, 1, 2, 1, 4, 64, 2);
    pedal(part, 0, 1);
    assert(check(part, &keys, found, 8) == 0);
    performer_part_destroy(part);

    /* a pedal that starts after the note's onset does not hold it, and one that ends before its end does not either */
    part = part_of(2);
    add(part, 1, 8, 7, 8, 48, 2);
    add(part, 1, 2, 1, 4, 64, 2);
    pedal(part, 0, 1);
    assert(check(part, &keys, found, 8) == 1);
    performer_part_destroy(part);
    part = part_of(2);
    add(part, 0, 1, 2, 1, 48, 2);
    add(part, 1, 2, 1, 4, 64, 2);
    pedal(part, 0, 1);
    assert(check(part, &keys, found, 8) == 1);
    performer_part_destroy(part);
}

/* Six right-hand notes struck together within an octave: the hand plays at most five. */
static void test_crowd(void) {
    Instrument keys = piano(false);
    PlayabilityFinding found[8];
    PerformerPart *part = part_of(2);
    const int midis[] = {60, 62, 64, 65, 67, 69};
    for (size_t i = 0; i < 6; i++) {
        add(part, 0, 1, 1, 4, midis[i], 1);
    }
    assert(check(part, &keys, found, 8) == 1);
    assert(found[0].rule == PLAYABILITY_HAND_CROWD && found[0].staff == 1 && found[0].count == 6 && found[0].limit == 5);
    assert(found[0].bar == 1 && beat_is(&found[0], 1, 1));
    assert(strcmp(playability_rule_code(found[0].rule), "hand_crowd") == 0);
    performer_part_destroy(part);
}

/* A left-hand G4 above a right-hand E4 crosses; an instrument whose hands may cross has no finding. */
static void test_crossing(void) {
    PlayabilityFinding found[8];
    PerformerPart *part = part_of(2);
    add(part, 0, 1, 1, 4, 64, 1);
    add(part, 0, 1, 1, 4, 67, 2);
    Instrument keys = piano(false);
    assert(check(part, &keys, found, 8) == 1);
    assert(found[0].rule == PLAYABILITY_HAND_CROSSING && found[0].staff == 2 && found[0].bar == 1 && beat_is(&found[0], 1, 1));
    assert(strcmp(playability_rule_code(found[0].rule), "hand_crossing") == 0);
    Instrument free_hands = piano(true);
    assert(check(part, &free_hands, found, 8) == 0);
    performer_part_destroy(part);
}

/* C4 in both hands at once is one key sounded twice; a note at MIDI 20 is below the piano. */
static void test_shared_key_and_range(void) {
    Instrument keys = piano(false);
    PlayabilityFinding found[8];
    PerformerPart *part = part_of(2);
    add(part, 0, 1, 1, 4, 60, 1);
    add(part, 0, 1, 1, 4, 60, 2);
    assert(check(part, &keys, found, 8) == 1);
    assert(found[0].rule == PLAYABILITY_SHARED_KEY && found[0].midi == 60 && found[0].staff == 1 && found[0].bar == 1);
    assert(strcmp(playability_rule_code(found[0].rule), "shared_key") == 0);
    performer_part_destroy(part);

    part = part_of(2);
    add(part, 0, 1, 1, 4, 20, 2);
    assert(check(part, &keys, found, 8) == 1);
    assert(found[0].rule == PLAYABILITY_OUT_OF_RANGE && found[0].midi == 20 && found[0].staff == 2);
    assert(strcmp(playability_rule_code(found[0].rule), "out_of_range") == 0);
    performer_part_destroy(part);

    /* a note held under a later one on the same key: both sound at the later onset */
    part = part_of(2);
    add(part, 0, 1, 1, 2, 60, 1);
    add(part, 1, 4, 1, 4, 60, 2);
    assert(check(part, &keys, found, 8) == 1 && found[0].midi == 60 && beat_is(&found[0], 2, 1));
    performer_part_destroy(part);
}

/* A melody with a bass a tenth apart, each in its own hand, gives nothing. */
static void test_comfortable(void) {
    Instrument keys = piano(false);
    PlayabilityFinding found[8];
    PerformerPart *part = part_of(2);
    for (int beat = 0; beat < 4; beat++) {
        add(part, beat, 4, 1, 4, 64, 1);
        add(part, beat, 4, 1, 4, 48, 2);
    }
    assert(check(part, &keys, found, 8) == 0);
    performer_part_destroy(part);
}

/* `count` is how many findings there are; `out` holds the first `max`, in time order then rule order. */
static void test_max(void) {
    Instrument keys = piano(false);
    PlayabilityFinding found[8];
    PerformerPart *part = part_of(2);
    add(part, 0, 1, 1, 4, 20, 1);
    add(part, 1, 4, 1, 4, 19, 1);
    add(part, 1, 2, 1, 4, 18, 1);
    assert(check(part, &keys, found, 1) == 3 && found[0].midi == 20);
    assert(check(part, &keys, NULL, 0) == 3);
    assert(check(part, &keys, found, 8) == 3 && found[1].midi == 19 && found[2].midi == 18 && beat_is(&found[2], 3, 1));
    performer_part_destroy(part);

    /* at one onset the rules come in the enum's order: range, stretch, crowd, crossing, shared key */
    part = part_of(2);
    add(part, 0, 1, 1, 4, 20, 2);
    add(part, 0, 1, 1, 4, 50, 2);
    add(part, 0, 1, 1, 4, 64, 2);
    add(part, 0, 1, 1, 4, 62, 1);
    add(part, 0, 1, 1, 4, 64, 1);
    assert(check(part, &keys, found, 8) == 4);
    assert(found[0].rule == PLAYABILITY_OUT_OF_RANGE && found[1].rule == PLAYABILITY_HAND_STRETCH && found[1].value == 44);
    assert(found[2].rule == PLAYABILITY_HAND_CROSSING && found[3].rule == PLAYABILITY_SHARED_KEY && found[3].midi == 64);
    performer_part_destroy(part);
}

/* A part of one staff has no hands: only the range and shared keys are found. */
static void test_one_staff(void) {
    Instrument keys = piano(false);
    PlayabilityFinding found[8];
    PerformerPart *part = part_of(1);
    add(part, 0, 1, 1, 4, 20, 1);
    for (int i = 0; i < 7; i++) {
        add(part, 1, 4, 1, 4, 60 + 3 * i, 1);
    }
    add(part, 1, 4, 1, 4, 60, 1);
    assert(check(part, &keys, found, 8) == 2);
    assert(found[0].rule == PLAYABILITY_OUT_OF_RANGE && found[1].rule == PLAYABILITY_SHARED_KEY && found[1].midi == 60);
    performer_part_destroy(part);

    /* an instrument without keyboard fields has no hands either */
    Instrument flat = piano(false);
    flat.has_keyboard = false;
    part = part_of(2);
    add(part, 0, 1, 1, 1, 48, 2);
    add(part, 1, 2, 1, 4, 64, 2);
    assert(check(part, &flat, found, 8) == 0);
    flat.has_range = false;
    performer_part_destroy(part);
    part = part_of(2);
    add(part, 0, 1, 1, 4, 20, 1);
    assert(check(part, &flat, found, 8) == 0); /* no range, no finding */
    performer_part_destroy(part);
}

/* The bar and the beat come from the movement's meter map, or from 4/4 when it has none. */
static void test_bar_and_beat(void) {
    Instrument keys = piano(false);
    PlayabilityFinding found[2];
    PerformerPart *part = part_of(2);
    add(part, 3, 2, 1, 8, 20, 1); /* bar 2, half a bar in: beat 3 */
    for (int with_map = 0; with_map < 2; with_map++) {
        Movement *m = movement(with_map == 1);
        size_t count = 0;
        assert(playability_check(m, part, &keys, found, 2, &count) == REALIZATION_OK && count == 1);
        assert(found[0].bar == 2 && beat_is(&found[0], 3, 1));
        movement_destroy(m);
    }
    performer_part_destroy(part);
}

static void test_refusals(void) {
    Instrument keys = piano(false);
    PlayabilityFinding found[2];
    size_t count = 7;
    Movement *m = movement(false);
    PerformerPart *part = part_of(2);
    add(part, 0, 1, 1, 4, 60, 1);
    assert(playability_check(NULL, part, &keys, found, 2, &count) == REALIZATION_ERR_NULL);
    assert(playability_check(m, NULL, &keys, found, 2, &count) == REALIZATION_ERR_NULL);
    assert(playability_check(m, part, NULL, found, 2, &count) == REALIZATION_ERR_NULL);
    assert(playability_check(m, part, &keys, found, 2, NULL) == REALIZATION_ERR_NULL);
    assert(playability_check(m, part, &keys, NULL, 2, &count) == REALIZATION_ERR_NULL);
    assert(playability_rule_code((PlayabilityRule)99) == NULL);

    /* a percussion part has no findings */
    PerformerPart *kit = part_of(1);
    add(kit, 0, 1, 1, 4, 20, 1);
    add(kit, 0, 1, 1, 4, 20, 1);
    assert(performer_part_set_percussion(kit, true) == REALIZATION_OK);
    assert(playability_check(m, kit, &keys, found, 2, &count) == REALIZATION_OK && count == 0);
    performer_part_destroy(kit);
    performer_part_destroy(part);
    movement_destroy(m);
}

int main(void) {
    test_stretch();
    test_crowd();
    test_crossing();
    test_shared_key_and_range();
    test_comfortable();
    test_max();
    test_one_staff();
    test_bar_and_beat();
    test_refusals();
    puts("realization_playability: all tests passed");
    return 0;
}
