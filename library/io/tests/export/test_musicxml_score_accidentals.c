#include "io/tests/export/score_test_util.h"

/* musicxml_export_write_score: <accidental> where a reader needs a sign (R-786 (2)): the sign of the note's own alter when it differs from
   the key signature or from the last note of its letter and octave in the measure. */

static char *write_score(const TestBag *bag, const MusicXmlExportKeySignature *keys, size_t key_count) {
    MusicXmlExportScore score;
    memset(&score, 0, sizeof(score));
    score.events = bag->events;
    score.count = bag->count;
    score.key_signatures = keys;
    score.key_signature_count = key_count;
    char *xml = NULL;
    assert(musicxml_export_write_score(&score, &xml) == MUSICXML_EXPORT_OK);
    assert(xml != NULL);
    return xml;
}

/* The sign written on the note with this xml:id: "" for none, else the text of its <accidental>. */
static const char *sign_of(const char *xml, const char *id, char *sign, size_t size) {
    char open[64];
    snprintf(open, sizeof(open), "<note xml:id=\"%s\">", id);
    const char *note = strstr(xml, open);
    assert(note != NULL);
    const char *end = strstr(note, "</note>");
    const char *at = strstr(note, "<accidental>");
    sign[0] = '\0';
    if (at != NULL && at < end) {
        at += strlen("<accidental>");
        size_t length = (size_t)(strstr(at, "</accidental>") - at);
        assert(length < size);
        memcpy(sign, at, length);
        sign[length] = '\0';
    }
    return sign;
}

#define ASSERT_SIGN(xml, id, expected)                                  \
    do {                                                                \
        char sign[32];                                                  \
        assert(strcmp(sign_of((xml), (id), sign, sizeof(sign)), (expected)) == 0); \
    } while (0)

static void add_quarter(TestBag *bag, const char *id, long at_n, unsigned long at_d, PitchLetter letter, int accidental, int octave) {
    bag_add(bag, tu_note(id, at_n, at_d, 1, 4, letter, accidental, octave, NULL), 0, 1);
}

/* C major: a sharp once, then not again in the measure, a natural after it, a sign again in the next measure. */
static void test_signs_in_a_measure(void) {
    TestBag bag;
    memset(&bag, 0, sizeof(bag));
    add_quarter(&bag, "a", 0, 1, PITCH_LETTER_F, 1, 4);
    add_quarter(&bag, "b", 1, 4, PITCH_LETTER_F, 1, 4);
    add_quarter(&bag, "c", 1, 2, PITCH_LETTER_F, 0, 4);
    add_quarter(&bag, "d", 3, 4, PITCH_LETTER_F, 1, 5); /* another octave has its own state */
    add_quarter(&bag, "e", 1, 1, PITCH_LETTER_F, 1, 4); /* the next measure */
    add_quarter(&bag, "f", 5, 4, PITCH_LETTER_G, 0, 4); /* a note of the key signature: none */
    char *xml = write_score(&bag, NULL, 0);
    ASSERT_SIGN(xml, "a", "sharp");
    ASSERT_SIGN(xml, "b", "");
    ASSERT_SIGN(xml, "c", "natural");
    ASSERT_SIGN(xml, "d", "sharp");
    ASSERT_SIGN(xml, "e", "sharp");
    ASSERT_SIGN(xml, "f", "");
    /* after <type> and before <time-modification> and <staff>: the order the schema asks for */
    assert(TU_HAS(xml, "<type>quarter</type>\n        <accidental>sharp</accidental>\n"));
    free(xml);
    bag_free(&bag);
}

/* A tied continuation across the barline has no sign. */
static void test_tie_continuation(void) {
    TestBag bag;
    memset(&bag, 0, sizeof(bag));
    bag_add(&bag, tu_note("t", 3, 4, 1, 2, PITCH_LETTER_F, 1, 4, NULL), 0, 1);
    char *xml = write_score(&bag, NULL, 0);
    ASSERT_SIGN(xml, "t_a", "sharp");
    ASSERT_SIGN(xml, "t_b", "");
    free(xml);
    bag_free(&bag);
}

/* A key of one flat (D minor): C-sharp is a sharp, B-flat none, B natural a natural, and a chord member is a note like any other. */
static void test_key_signature(void) {
    const MusicXmlExportKeySignature key = {-1, MUSICXML_EXPORT_MODE_MINOR, {{0, 1}}, 0};
    TestBag bag;
    memset(&bag, 0, sizeof(bag));
    add_quarter(&bag, "a", 0, 1, PITCH_LETTER_C, 1, 5);
    add_quarter(&bag, "b", 1, 4, PITCH_LETTER_B, -1, 4);
    add_quarter(&bag, "c", 1, 2, PITCH_LETTER_B, 0, 4);
    add_quarter(&bag, "d", 3, 4, PITCH_LETTER_E, 0, 4);
    add_quarter(&bag, "e", 3, 4, PITCH_LETTER_E, -1, 4); /* sounds with d on the same beat: a chord of two notes of one letter */
    char *xml = write_score(&bag, &key, 1);
    ASSERT_SIGN(xml, "a", "sharp");
    ASSERT_SIGN(xml, "b", "");
    ASSERT_SIGN(xml, "c", "natural");
    ASSERT_SIGN(xml, "d", "");
    ASSERT_SIGN(xml, "e", "flat");
    free(xml);
    bag_free(&bag);
}

int main(void) {
    test_signs_in_a_measure();
    test_tie_continuation();
    test_key_signature();
    return 0;
}
