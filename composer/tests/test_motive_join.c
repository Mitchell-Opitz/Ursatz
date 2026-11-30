#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ursatz_composer/motive.h>

#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

/*
 * motive_join (B1 of P72, R-808): the Knight and the Hornet, written for P72 (phases/P72-measure/prototype.py), read in
 * C minor 4/4 and joined by segments, with a transposition, with pickups and through every refusal.
 */

#define KNIGHT "1:e 3:e 5:e 3:e 1:q 5:q"
#define HORNET "5:q 6:e 5:e 4:q 3:q 2:e 3:e 4:e 2:e 7,:h"

static const PlanMeter FOUR_FOUR = {4, 4, 0};
static const PlanMeter THREE_FOUR = {3, 4, 0};

static Motive read_degrees(const char *text, PlanMeter meter, SpelledKey key, bool pickup) {
    MotiveOptions options;
    memset(&options, 0, sizeof options);
    options.knowledge = test_knowledge();
    options.has_meter = true;
    options.meter = meter;
    options.has_key = true;
    options.key = key;
    if (pickup) {
        options.has_pickup = true;
        options.pickup = (Rational){1, 4};
    }
    Motive motive;
    MotiveError error;
    memset(&error, 0, sizeof error);
    assert(motive_from_degrees_text(text, &options, &motive, &error) == MOTIVE_OK);
    return motive;
}

static MotiveJoinPart whole(const Motive *motive, int transpose) {
    MotiveJoinPart part;
    memset(&part, 0, sizeof part);
    part.motive = motive;
    part.transpose = transpose;
    return part;
}

static MotiveJoinPart segment(const Motive *motive, size_t first, size_t last, int transpose) {
    MotiveJoinPart part = whole(motive, transpose);
    part.has_segment = true;
    part.segment.first = first;
    part.segment.last = last;
    return part;
}

static void expect_degrees(const Motive *motive, const char *expected) {
    char *text = motive_to_degrees_text(motive);
    if (!text || strcmp(text, expected) != 0) {
        fprintf(stderr, "degrees: got \"%s\", expected \"%s\"\n", text ? text : "(null)", expected);
    }
    assert(text && strcmp(text, expected) == 0);
    free(text);
}

static void expect_refused(const MotiveJoinPart *parts, size_t count, MotiveJoinResult expected, size_t expected_part) {
    Motive out;
    size_t failed = 99;
    MotiveJoinResult result = motive_join(parts, count, &out, &failed);
    if (result != expected || failed != expected_part) {
        fprintf(stderr, "refusal: got %s at part %zu, expected %s at part %zu\n", motive_join_result_name(result), failed,
                motive_join_result_name(expected), expected_part);
    }
    assert(result == expected && failed == expected_part);
}

int main(void) {
    SpelledKey c_minor = test_key(0, "minor");
    SpelledKey c_major = test_key(0, "major");
    Motive knight = read_degrees(KNIGHT, FOUR_FOUR, c_minor, false);
    Motive hornet = read_degrees(HORNET, FOUR_FOUR, c_minor, false);
    assert(knight.note_count == 6 && hornet.note_count == 10);

    /* The Knight whole, then the Hornet's notes 5 to 9: the two texts joined, two bars, features a and b. */
    Motive joined;
    size_t failed = 99;
    /* The Hornet has ten notes: its first bar is notes 0 to 4, its second bar notes 5 to 9. */
    MotiveJoinPart parts[MOTIVE_JOIN_PARTS_MAX] = {whole(&knight, 0), segment(&hornet, 5, 9, 0)};
    assert(motive_join(parts, 2, &joined, &failed) == MOTIVE_JOIN_OK && failed == 0);
    assert(joined.note_count == 11);
    expect_degrees(&joined, "1:e 3:e 5:e 3:e 1:q 5:q 2:e 3:e 4:e 2:e 7,:h");
    assert(joined.feature_count == 2);
    assert(strcmp(joined.features[0].label, "a") == 0 && joined.features[0].first == 0 && joined.features[0].last == 5);
    assert(strcmp(joined.features[1].label, "b") == 0 && joined.features[1].first == 6 && joined.features[1].last == 10);
    assert(joined.length.num == 2 && joined.length.den == 1);
    assert(joined.pickup.num == 0);
    assert(joined.form == MOTIVE_SKETCH_FORM_FULL && !joined.accompaniment);
    assert(joined.has_scale && joined.tonic_pc == knight.tonic_pc && joined.material == knight.material);

    /* The Hornet's first notes, then the Knight: 5 + 6 notes. */
    parts[0] = segment(&hornet, 0, 4, 0);
    parts[1] = whole(&knight, 0);
    assert(motive_join(parts, 2, &joined, &failed) == MOTIVE_JOIN_OK);
    assert(joined.note_count == 11);
    expect_degrees(&joined, "5:q 6:e 5:e 4:q 3:q 1:e 3:e 5:e 3:e 1:q 5:q");

    /* A transposition moves the part's notes by steps of the scale. */
    parts[0] = whole(&knight, 0);
    parts[1] = segment(&hornet, 5, 9, 2);
    assert(motive_join(parts, 2, &joined, &failed) == MOTIVE_JOIN_OK);
    expect_degrees(&joined, "1:e 3:e 5:e 3:e 1:q 5:q 4:e 5:e 6:e 4:e 2:h");
    parts[1] = segment(&hornet, 5, 9, -2);
    assert(motive_join(parts, 2, &joined, &failed) == MOTIVE_JOIN_OK);
    assert(joined.note_count == 11);

    /* Three and four parts. */
    MotiveJoinPart four[MOTIVE_JOIN_PARTS_MAX] = {whole(&knight, 0), whole(&knight, 1), whole(&knight, 2), whole(&knight, 3)};
    assert(motive_join(four, 3, &joined, &failed) == MOTIVE_JOIN_OK && joined.note_count == 18 && joined.feature_count == 3);
    assert(motive_join(four, 4, &joined, &failed) == MOTIVE_JOIN_OK && joined.note_count == 24 && joined.feature_count == 4);
    assert(strcmp(joined.features[3].label, "d") == 0 && joined.features[3].first == 18 && joined.features[3].last == 23);

    /* A pickup of part 0 is kept; one of part 1 is dropped. */
    Motive knight_pickup = read_degrees(KNIGHT, FOUR_FOUR, c_minor, true);
    assert(knight_pickup.pickup.num == 1 && knight_pickup.pickup.den == 4);
    parts[0] = whole(&knight_pickup, 0);
    parts[1] = whole(&hornet, 0);
    assert(motive_join(parts, 2, &joined, &failed) == MOTIVE_JOIN_OK);
    assert(joined.pickup.num == 1 && joined.pickup.den == 4 && joined.note_count == 16);
    parts[0] = whole(&hornet, 0);
    parts[1] = whole(&knight_pickup, 0);
    assert(motive_join(parts, 2, &joined, &failed) == MOTIVE_JOIN_OK);
    assert(joined.pickup.num == 0 && joined.note_count == 16);
    expect_degrees(&joined, HORNET " " KNIGHT);

    /* The refusals, each with its result and the part it names. */
    MotiveJoinPart pair[MOTIVE_JOIN_PARTS_MAX + 1] = {whole(&knight, 0), whole(&hornet, 0), whole(&knight, 0), whole(&knight, 0),
                                                      whole(&knight, 0)};
    expect_refused(pair, 1, MOTIVE_JOIN_ERR_PARTS, 0);
    expect_refused(pair, 5, MOTIVE_JOIN_ERR_PARTS, 0);
    assert(strcmp(motive_join_result_name(MOTIVE_JOIN_ERR_PARTS), "parts") == 0);

    Motive rhythm = hornet;
    rhythm.form = MOTIVE_SKETCH_FORM_RHYTHM;
    pair[1] = whole(&rhythm, 0);
    expect_refused(pair, 2, MOTIVE_JOIN_ERR_FORM, 1);
    Motive accompaniment = hornet;
    accompaniment.accompaniment = true;
    pair[1] = whole(&accompaniment, 0);
    expect_refused(pair, 2, MOTIVE_JOIN_ERR_FORM, 1);

    Motive major = read_degrees(HORNET, FOUR_FOUR, c_major, false);
    pair[1] = whole(&major, 0);
    expect_refused(pair, 2, MOTIVE_JOIN_ERR_KEY, 1);
    Motive waltz = read_degrees("1:q 3:q 5:q", THREE_FOUR, c_minor, false);
    pair[1] = whole(&waltz, 0);
    expect_refused(pair, 2, MOTIVE_JOIN_ERR_TIME, 1);

    pair[1] = segment(&hornet, 3, 3, 0);
    expect_refused(pair, 2, MOTIVE_JOIN_ERR_SEGMENT, 1);
    pair[1] = segment(&hornet, 5, 20, 0);
    expect_refused(pair, 2, MOTIVE_JOIN_ERR_SEGMENT, 1);
    pair[1] = whole(&hornet, 8);
    expect_refused(pair, 2, MOTIVE_JOIN_ERR_TRANSPOSE, 1);
    pair[1] = whole(&hornet, -8);
    expect_refused(pair, 2, MOTIVE_JOIN_ERR_TRANSPOSE, 1);

    /* 65 notes or more: four parts of 17 notes. */
    Motive run = read_degrees("1:s 2:s 3:s 4:s 5:s 4:s 3:s 2:s 1:s 2:s 3:s 4:s 5:s 4:s 3:s 2:s 1:s", FOUR_FOUR, c_minor, false);
    assert(run.note_count == 17);
    MotiveJoinPart runs[MOTIVE_JOIN_PARTS_MAX] = {whole(&run, 0), whole(&run, 0), whole(&run, 0), whole(&run, 0)};
    expect_refused(runs, 4, MOTIVE_JOIN_ERR_NOTES, 0);
    assert(motive_join(runs, 3, &joined, &failed) == MOTIVE_JOIN_OK && joined.note_count == 51);

    /* Nothing is written on a refusal. */
    Motive untouched = knight;
    size_t at = 0;
    assert(motive_join(pair, 1, &untouched, &at) == MOTIVE_JOIN_ERR_PARTS && motive_equal(&untouched, &knight));
    return 0;
}
