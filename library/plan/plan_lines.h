#ifndef URSATZ_PLAN_PLAN_LINES_H
#define URSATZ_PLAN_PLAN_LINES_H

#include <stddef.h>

#include "plan/plan.h"

/*
 * The lines, the scoring and the keyboard choices of a plan (R-818, R-819, R-832).
 *
 * `lines` names the inner voices of a plan that are lines of their own: a voice number (1 to 63, the plan's inner voice), a role
 * (`melody`, `harmony-line` and the rest of the realization's twelve role names: the plan does not know the list, the Composer
 * checks it) and a name. The melody and the bass are the plan's own lanes and need no entry. The voice blocks the Composer
 * uses (1 to 8 the accompaniment, 11 to 18 the arpeggio layer, 21 to 28 the pad layer, 31 the harmony line, 32 the counter-melody,
 * 41 on the drums) are in plan-lines.md.
 *
 * `scoring` says which performer part plays which line: an ensemble template by id, or a list of parts (an id, an instrument entry by
 * id, an optional name and the lines it plays, each a line id or a role name) with the assignments that move one line to one part.
 * A plan with neither writes the same bytes as before.
 *
 * `keyboard` says how a piano part is written (R-832): `hands` `lines` keeps the staff of each line as the scoring gives it, `fit`
 * fits the notes to two hands; `pedal` `none` writes no sustain pedal, `chords` one per chord, `pattern` follows the accompaniment
 * pattern's own `pedal`. A plan without it is written as before: the staves the scoring gives and no sustain pedal.
 *
 * Each is set whole, checked as below (PLAN_ERR_BAD_PAYLOAD), copied in and kept by plan_clone and the plan file.
 */

#define PLAN_LINES_MAX 32
#define PLAN_LINE_ROLE_MAX 24
#define PLAN_LINE_NAME_MAX 48
#define PLAN_SCORING_PARTS_MAX 16
#define PLAN_SCORING_PART_LINES_MAX 16
#define PLAN_SCORING_ASSIGN_MAX 32
#define PLAN_SCORING_TEXT_MAX 64

typedef struct {
    int voice;
    char role[PLAN_LINE_ROLE_MAX];
    char name[PLAN_LINE_NAME_MAX];
} PlanLine;

typedef struct {
    size_t count;
    PlanLine lines[PLAN_LINES_MAX];
} PlanLines;

typedef struct {
    char id[64];
    char instrument[64];
    char name[64];
    size_t line_count;
    char lines[16][64];
} PlanScoringPart;

typedef struct {
    char line[64];
    char part[64];
} PlanScoringAssign;

typedef struct {
    char ensemble[64];
    size_t part_count;
    PlanScoringPart parts[16];
    size_t assign_count;
    PlanScoringAssign assign[32];
} PlanScoring;

/*
 * Sets the plan's lines; NULL or a count of 0 clears them. PLAN_ERR_BAD_PAYLOAD (nothing changed) for a count above PLAN_LINES_MAX, a
 * voice outside 1 to 63 or used twice, a role that is not lowercase words joined by hyphens or is 24 or more characters, and a name
 * that is empty or 48 or more characters.
 */
PlanResult plan_set_lines(Plan *plan, const PlanLines *lines);
const PlanLines *plan_lines(const Plan *plan); /* NULL when the plan has none */

/*
 * Sets the plan's scoring; NULL clears it. PLAN_ERR_BAD_PAYLOAD (nothing changed) unless exactly one of `ensemble` (not empty) and
 * `parts` (1 to 16) is given; a part's id is a lowercase letter then lowercase letters, digits and hyphens, its instrument is not
 * empty, it names 1 to 16 lines each not empty (its name may be empty); every assignment names a line and a part that are not empty,
 * at most 32; every text is under 64 characters.
 */
PlanResult plan_set_scoring(Plan *plan, const PlanScoring *scoring);
const PlanScoring *plan_scoring(const Plan *plan); /* NULL when the plan has none */

typedef enum { PLAN_KEYBOARD_HANDS_LINES, PLAN_KEYBOARD_HANDS_FIT } PlanKeyboardHands;
typedef enum { PLAN_KEYBOARD_PEDAL_NONE, PLAN_KEYBOARD_PEDAL_CHORDS, PLAN_KEYBOARD_PEDAL_PATTERN } PlanKeyboardPedal;

typedef struct {
    PlanKeyboardHands hands;
    PlanKeyboardPedal pedal;
} PlanKeyboard;

/* Sets the plan's keyboard choices; NULL clears them. PLAN_ERR_BAD_PAYLOAD (nothing changed) for a value outside the enums. */
PlanResult plan_set_keyboard(Plan *plan, const PlanKeyboard *keyboard);
const PlanKeyboard *plan_keyboard(const Plan *plan); /* NULL when the plan has none */

/*
 * The first refusal of a set the plan files read too: NULL when it is valid, else the reason, and in `where` (when not NULL) the path
 * of the member at fault from the document's root ("lines[1].voice", "scoring.parts[0].lines[2]", "scoring.assign[0].part").
 */
const char *plan_lines_problem(const PlanLines *lines, char *where, size_t where_size);
const char *plan_scoring_problem(const PlanScoring *scoring, char *where, size_t where_size);

#endif
