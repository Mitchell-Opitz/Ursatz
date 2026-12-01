#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "realization/arrangement.h"
#include "realization/line.h"
#include "realization/movement.h"
#include "realization/performer_part.h"
#include "realization_test_access.h"

/*
 * The arrangement (R-819): lines melody, bass, inner-1 (accompaniment), inner-31 (harmony-line) and inner-41 (drums) over the parts
 * trumpet, horn, bass, piano and drums: five parts, each line in its part, the drums part percussion; an assign moves the harmony line
 * to the trumpet part (voice 2); a part list without `accompaniment` refuses inner-1 with its message; a part no line goes to is not
 * made; `only_part` makes one part; a two-staff part puts the bass on staff 2; an assign by role.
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

static Line *make_line(const char *id, LineRole role, const int *midis, size_t count) {
    Line *line = NULL;
    assert(line_create(id, role, NULL, &line) == REALIZATION_OK);
    for (size_t i = 0; i < count; i++) {
        LineNote note;
        memset(&note, 0, sizeof(note));
        snprintf(note.id, sizeof(note.id), "n%zu", i);
        note.onset = at((long long)i, 4);
        note.duration = length(1, 4);
        note.midi = midis[i];
        assert(line_add_note(line, &note) == REALIZATION_OK);
    }
    return line;
}

static Movement *make_movement(void) {
    static const int melody[] = {72, 74, 76};
    static const int bass[] = {48, 43, 45};
    static const int accompaniment[] = {60, 64, 67};
    static const int harmony[] = {64, 65, 67};
    static const int drums[] = {36, 42, 38};
    Movement *m = NULL;
    assert(movement_create("m1", "Beat", &m) == REALIZATION_OK);
    assert(movement_add_line(m, make_line("melody", LINE_ROLE_MELODY, melody, 3)) == REALIZATION_OK);
    assert(movement_add_line(m, make_line("bass", LINE_ROLE_BASS, bass, 3)) == REALIZATION_OK);
    assert(movement_add_line(m, make_line("inner-1", LINE_ROLE_ACCOMPANIMENT, accompaniment, 3)) == REALIZATION_OK);
    assert(movement_add_line(m, make_line("inner-31", LINE_ROLE_HARMONY_LINE, harmony, 3)) == REALIZATION_OK);
    assert(movement_add_line(m, make_line("inner-41", LINE_ROLE_DRUMS, drums, 3)) == REALIZATION_OK);
    return m;
}

#define INSTRUMENT(var, id_, name_, program_, staves_, kit_)                                                                \
    static const Instrument var = {id_, name_, "x", 0, staves_, {INSTRUMENT_CLEF_TREBLE, INSTRUMENT_CLEF_BASS}, 0, 127, false, 0, 0, \
                                   program_, false, false, kit_}

INSTRUMENT(TRUMPET, "general-midi.instrument.trumpet", "Trumpet", 56, 1, false);
INSTRUMENT(HORN, "general-midi.instrument.french-horn", "French horn", 60, 1, false);
INSTRUMENT(BASS, "general-midi.instrument.electric-bass", "Electric bass", 33, 1, false);
INSTRUMENT(PIANO, "omt.instrument.piano", "Piano", 0, 2, false);
INSTRUMENT(KIT, "general-midi.instrument.percussion", "Drum kit", 0, 1, true);

static const char *const MELODY[] = {"melody"};
static const char *const HARMONY[] = {"harmony-line"};
static const char *const BASS_LINES[] = {"bass"};
static const char *const ACCOMPANIMENT[] = {"accompaniment"};
static const char *const DRUMS[] = {"drums"};

static void five_parts(ArrangementPart parts[5]) {
    parts[0] = (ArrangementPart){"trumpet", &TRUMPET, NULL, 2, MELODY, 1};
    parts[1] = (ArrangementPart){"horn", &HORN, "Horns", 2, HARMONY, 1};
    parts[2] = (ArrangementPart){"bass", &BASS, NULL, 1, BASS_LINES, 1};
    parts[3] = (ArrangementPart){"piano", &PIANO, NULL, 1, ACCOMPANIMENT, 1};
    parts[4] = (ArrangementPart){"drums", &KIT, NULL, 1, DRUMS, 1};
}

static const ScoringAssignment *assignment_of(const Movement *m, const char *line) {
    for (size_t i = 0; i < movement_assignment_count(m); i++) {
        if (strcmp(movement_assignment_at(m, i)->line, line) == 0) {
            return movement_assignment_at(m, i);
        }
    }
    return NULL;
}

static void test_five_parts(void) {
    Movement *m = make_movement();
    ArrangementPart parts[5];
    five_parts(parts);
    char message[128];
    assert(movement_arrange(m, parts, 5, NULL, 0, NULL, "", message, sizeof(message)) == REALIZATION_OK && message[0] == '\0');
    assert(movement_part_count(m) == 5 && movement_assignment_count(m) == 5);
    static const char *const ids[5] = {"trumpet", "horn", "bass", "piano", "drums"};
    for (size_t i = 0; i < 5; i++) {
        assert(strcmp(performer_part_id(movement_part_at(m, i)), ids[i]) == 0);
        assert(performer_part_note_count(movement_part_at(m, i)) == 3);
    }
    const PerformerPart *trumpet = movement_part_named(m, "trumpet");
    assert(performer_part_midi_program(trumpet) == 56 && performer_part_players(trumpet) == 2 && !performer_part_percussion(trumpet));
    assert(strcmp(performer_part_name(trumpet), "Trumpet") == 0 && strcmp(performer_part_name(movement_part_named(m, "horn")), "Horns") == 0);
    assert(strcmp(performer_part_instrument(trumpet), "general-midi.instrument.trumpet") == 0);
    const PerformerPart *drums = movement_part_named(m, "drums");
    assert(performer_part_percussion(drums) && performer_part_staff_count(drums) == 1);
    assert(performer_part_note_at(drums, 0)->midi == 36 && performer_part_note_at(drums, 1)->midi == 42);
    /* each line in its part, whole, voice 1 and the right staff */
    const char *parts_of[5][2] = {{"melody", "trumpet"}, {"bass", "bass"}, {"inner-1", "piano"}, {"inner-31", "horn"}, {"inner-41", "drums"}};
    for (size_t i = 0; i < 5; i++) {
        const ScoringAssignment *a = assignment_of(m, parts_of[i][0]);
        assert(a != NULL && strcmp(a->part, parts_of[i][1]) == 0 && a->whole && a->voice == 1);
        char expected[REALIZATION_ID_MAX];
        snprintf(expected, sizeof(expected), "a-%s", parts_of[i][0]);
        assert(strcmp(a->id, expected) == 0);
    }
    assert(assignment_of(m, "inner-1")->staff == 2); /* an accompaniment line on the second staff of the piano */
    assert(assignment_of(m, "melody")->staff == 1);
    movement_destroy(m);
}

static void test_assign(void) {
    Movement *m = make_movement();
    ArrangementPart parts[5];
    five_parts(parts);
    const ArrangementAssign by_id[] = {{"inner-31", "trumpet"}};
    assert(movement_arrange(m, parts, 5, by_id, 1, NULL, "", NULL, 0) == REALIZATION_OK);
    assert(movement_part_count(m) == 4); /* the horns have no line now */
    assert(movement_part_named(m, "horn") == NULL);
    assert(assignment_of(m, "melody")->voice == 1 && assignment_of(m, "inner-31")->voice == 2);
    assert(strcmp(assignment_of(m, "inner-31")->part, "trumpet") == 0);
    assert(performer_part_note_count(movement_part_named(m, "trumpet")) == 6);
    movement_destroy(m);
    /* by role name */
    m = make_movement();
    const ArrangementAssign by_role[] = {{"harmony-line", "trumpet"}};
    assert(movement_arrange(m, parts, 5, by_role, 1, NULL, "", NULL, 0) == REALIZATION_OK);
    assert(strcmp(assignment_of(m, "inner-31")->part, "trumpet") == 0 && assignment_of(m, "inner-31")->voice == 2);
    movement_destroy(m);
    /* an assign naming no part */
    m = make_movement();
    const ArrangementAssign unknown[] = {{"inner-31", "tuba"}};
    char message[128];
    assert(movement_arrange(m, parts, 5, unknown, 1, NULL, "", message, sizeof(message)) == REALIZATION_ERR_UNKNOWN_REFERENCE);
    assert(strstr(message, "tuba") != NULL && movement_part_count(m) == 0 && movement_assignment_count(m) == 0);
    movement_destroy(m);
}

static void test_no_part_for_a_line(void) {
    Movement *m = make_movement();
    ArrangementPart parts[5];
    five_parts(parts);
    parts[3].lines = HARMONY; /* the piano no longer lists accompaniment; the horn lists harmony-line, no part lists accompaniment */
    parts[3].line_count = 1;
    char message[128];
    assert(movement_arrange(m, parts, 5, NULL, 0, NULL, "", message, sizeof(message)) == REALIZATION_ERR_BAD_VALUE);
    assert(strcmp(message, "line inner-1 (accompaniment) has no part") == 0);
    assert(movement_part_count(m) == 0 && movement_assignment_count(m) == 0); /* nothing changed */
    movement_destroy(m);
    /* a line is found by its id before its role */
    m = make_movement();
    static const char *const by_id[] = {"inner-31"};
    ArrangementPart listing[5];
    five_parts(listing);
    listing[2] = (ArrangementPart){"bass", &BASS, NULL, 1, by_id, 1}; /* the bass part lists the harmony line's id, the horn its role */
    assert(movement_arrange(m, listing, 5, NULL, 0, NULL, "", message, sizeof(message)) == REALIZATION_OK);
    assert(strcmp(assignment_of(m, "inner-31")->part, "bass") == 0);  /* the id wins over the role */
    assert(strcmp(assignment_of(m, "bass")->part, "piano") == 0);     /* the bass line: no id, no role listed, so accompaniment */
    assert(movement_part_named(m, "horn") == NULL);
    movement_destroy(m);
}

static void test_unused_and_only_part(void) {
    Movement *m = make_movement();
    ArrangementPart parts[6];
    five_parts(parts);
    static const char *const FLUTE_LINES[] = {"pad"};
    static const Instrument FLUTE = {"general-midi.instrument.flute", "Flute", "woodwinds", 0, 1, {INSTRUMENT_CLEF_TREBLE}, 0, 127, false, 0, 0, 73, false, false, false};
    parts[5] = (ArrangementPart){"flute", &FLUTE, NULL, 1, FLUTE_LINES, 1};
    assert(movement_arrange(m, parts, 6, NULL, 0, NULL, "", NULL, 0) == REALIZATION_OK);
    assert(movement_part_count(m) == 5 && movement_part_named(m, "flute") == NULL); /* a part no line goes to is not made */
    movement_destroy(m);
    /* only_part: one part with its lines, the others get no assignment */
    m = make_movement();
    char message[128];
    assert(movement_arrange(m, parts, 6, NULL, 0, "trumpet", "", message, sizeof(message)) == REALIZATION_OK);
    assert(movement_part_count(m) == 1 && strcmp(performer_part_id(movement_part_at(m, 0)), "trumpet") == 0);
    assert(movement_assignment_count(m) == 1 && performer_part_note_count(movement_part_at(m, 0)) == 3);
    movement_destroy(m);
    m = make_movement();
    assert(movement_arrange(m, parts, 6, NULL, 0, "flute", "", message, sizeof(message)) == REALIZATION_ERR_UNKNOWN_REFERENCE);
    assert(strstr(message, "no part 'flute'") != NULL && movement_part_count(m) == 0);
    assert(movement_arrange(m, parts, 6, NULL, 0, "tuba", "", message, sizeof(message)) == REALIZATION_ERR_UNKNOWN_REFERENCE);
    movement_destroy(m);
}

static void test_staves(void) {
    Movement *m = make_movement();
    static const char *const ALL[] = {"melody", "bass", "accompaniment", "harmony-line"};
    static const char *const NONE[] = {"drums"};
    ArrangementPart parts[2] = {{"piano", &PIANO, NULL, 1, ALL, 4}, {"drums", &KIT, NULL, 1, NONE, 1}};
    assert(movement_arrange(m, parts, 2, NULL, 0, NULL, "", NULL, 0) == REALIZATION_OK);
    assert(assignment_of(m, "bass")->staff == 2 && assignment_of(m, "melody")->staff == 1 && assignment_of(m, "inner-1")->staff == 2);
    assert(assignment_of(m, "inner-31")->staff == 1); /* mean pitch 65: staff 1 */
    assert(assignment_of(m, "melody")->voice == 1 && assignment_of(m, "bass")->voice == 2 && assignment_of(m, "inner-31")->voice == 4);
    assert(assignment_of(m, "inner-41")->staff == 1 && assignment_of(m, "inner-41")->voice == 1);
    movement_destroy(m);
}

static void test_refused_movement(void) {
    ArrangementPart parts[5];
    five_parts(parts);
    Movement *m = make_movement();
    assert(movement_arrange(m, parts, 5, NULL, 0, NULL, "", NULL, 0) == REALIZATION_OK);
    assert(movement_arrange(m, parts, 5, NULL, 0, NULL, "", NULL, 0) == REALIZATION_ERR_BAD_VALUE); /* it already holds parts */
    movement_destroy(m);
    m = make_movement();
    assert(movement_arrange(m, parts, 0, NULL, 0, NULL, "", NULL, 0) == REALIZATION_ERR_BAD_VALUE);
    assert(movement_arrange(NULL, parts, 5, NULL, 0, NULL, "", NULL, 0) == REALIZATION_ERR_NULL);
    parts[0].id = "Trumpet"; /* not a valid part id? ids are realization ids: letters, digits and hyphens */
    parts[0].players = 0;
    assert(movement_arrange(m, parts, 5, NULL, 0, NULL, "", NULL, 0) == REALIZATION_ERR_BAD_VALUE);
    assert(movement_part_count(m) == 0);
    movement_destroy(m);
}

int main(void) {
    test_five_parts();
    test_assign();
    test_no_part_for_a_line();
    test_unused_and_only_part();
    test_staves();
    test_refused_movement();
    puts("realization_arrangement: all tests passed");
    return 0;
}
