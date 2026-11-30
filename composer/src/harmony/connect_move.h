#ifndef URSATZ_COMPOSER_CONNECT_MOVE_H
#define URSATZ_COMPOSER_CONNECT_MOVE_H

#include <stdbool.h>
#include <stddef.h>

#include <common/status.h>
#include <plan/plan_lanes.h>
#include <theory/knowledge/relation.h>
#include <theory/tonality/spelled_key.h>
#include <ursatz_composer/harmony_chords.h>

/*
 * The connecting move planner (R-796): the chords of a connecting phrase from two keys, a move and a smoothness. A connecting phrase of 4 or
 * 8 bars reads its first half in the key before it and its second half in its own key. Its chords are I of the first key, X (a chord of the
 * first key), Y (a chord of the second key) and the dominant seventh of the second key, each held for bars / 4 bars.
 * The rules are those of phases/P71-measure/connect_move.py, which the tests pin.
 */

typedef enum { CONNECT_MOVE_PIVOT, CONNECT_MOVE_COMMON_TONE, CONNECT_MOVE_CHROMATIC, CONNECT_MOVE_DIRECT } ConnectMove;

typedef enum { CONNECT_SMOOTH, CONNECT_ABRUPT } ConnectSmoothness;

#define CONNECT_BARS_MAX 8

typedef struct {
    size_t bars;                                    /* 4 or 8 */
    char chords[CONNECT_BARS_MAX][PLAN_ROMAN_NUMERAL_MAX]; /* bar b's chord text; the bars before the half read in the first key, the rest in the second */
    int x_degree;                                   /* the degree of X in the first key, 1 to 7 */
    int y_degree;                                   /* the degree of Y in the second key, 1 to 7 (5 when y_dominant) */
    bool y_dominant;                                /* Y is the dominant seventh (an abrupt move) */
    int common[3];                                  /* the pitch classes X and Y share, ascending (common tone, pivot) */
    size_t common_count;
    int from_notes[3];                              /* the pitch classes of X, root, third, fifth */
    int to_notes[3];                                /* the pitch class of Y each of them moves to by the least voice motion */
    int steps[3];                                   /* the semitones each moves (0 to 6) */
    ConnectMove move;
    ConnectSmoothness smoothness;
} ConnectPlan;

const char *connect_move_name(ConnectMove move);
bool connect_move_from_name(const char *name, ConnectMove *out);
const char *connect_smoothness_name(ConnectSmoothness smoothness);
bool connect_smoothness_from_name(const char *name, ConnectSmoothness *out);

/*
 * Plans the chords of a connecting phrase of `bars` (4 or 8) from `from` to `to`. URSATZ_OK, or URSATZ_ERR_UNSATISFIABLE with `message` when the
 * move cannot be made between the two keys (they share no chord; no chord shares a tone, or moves by step) or a key is modal; *out is then
 * untouched. URSATZ_ERR_REQUEST for a bars count other than 4 or 8, or an unusable argument.
 */
UrsatzStatus connect_move_plan(const ComposerChords *chords, const SpelledKey *from, const SpelledKey *to, ConnectMove move,
                               ConnectSmoothness smoothness, size_t bars, ConnectPlan *out, char *message, size_t message_size);

/*
 * The move a connecting phrase takes when its section names none: the first of the relation's `moves` (a NULL relation or one with none is
 * skipped) that connect_move_plan makes for 4 bars, else pivot when it makes it, else chromatic, else direct.
 */
ConnectMove connect_move_default(const Relation *relation, const ComposerChords *chords, const SpelledKey *from, const SpelledKey *to,
                                 ConnectSmoothness smoothness);

#endif
