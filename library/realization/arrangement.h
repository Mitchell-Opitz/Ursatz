#ifndef URSATZ_REALIZATION_ARRANGEMENT_H
#define URSATZ_REALIZATION_ARRANGEMENT_H

#include <stddef.h>

#include "realization/movement.h"
#include "realization/realization.h"
#include "theory/knowledge/instrument.h"

/*
 * The arrangement (R-819): the lines of a movement given to performer parts by an ensemble or a part list, the general form of the
 * piano reduction (piano_reduction.h). Like it, this header includes the K12 instrument.
 *
 * An ArrangementPart is a part to make: its id (a valid realization id), the instrument entry it is for, a name (NULL: the
 * instrument's), the number of players (1 or more) and the lines it plays, each a line id or a role name (`lines`, `line_count`,
 * borrowed). An ArrangementAssign moves one line, by line id or by role name, to one part, by part id.
 */
typedef struct {
    const char *id;
    const Instrument *instrument;
    const char *name;
    int players;
    const char *const *lines;
    size_t line_count;
} ArrangementPart;

typedef struct {
    const char *line;
    const char *part;
} ArrangementAssign;

/*
 * Scores the lines of `movement` into parts. Refused with BAD_VALUE, and nothing changed, when the movement already holds parts or
 * assignments or a part has a bad id, no instrument, fewer than one player or a name that does not fit. For each line in movement
 * order the part is: the one an assign names (by the line's id, else by its role name), else the first part that lists the line's id,
 * else the first that lists its role name (`line_role_name`), else the first that lists `accompaniment`; a line with none is BAD_VALUE
 * with the message "line <id> (<role>) has no part", and an assign that names no part is UNKNOWN_REFERENCE. Only the parts a line goes
 * to are made, in the order given. With `only_part` (not NULL) only that part is made, with the lines bound to it; the lines bound to
 * other parts get no assignment (an `only_part` that names no part given, or a part no line goes to, is UNKNOWN_REFERENCE "no part '<id>'").
 *
 * A part is made as `performer_part_create(id, instrument id, name or the instrument's, 1, players, the instrument's staves, its
 * General MIDI program)`, marked percussion when the instrument is. Each line gets one whole-line assignment `a-<line id>`: its voice
 * is its order in the part from 1; its staff is 1, unless the part has two or more staves and the line is a bass or accompaniment line
 * or its notes' mean MIDI number is below 60 (an empty line is staff 1), which is staff 2, as the piano reduction chooses. Then the
 * movement is scored with `run` (movement_score).
 *
 * `message` (when not NULL, `message_size` bytes) holds the reason of a refusal, "" otherwise.
 */
RealizationResult movement_arrange(Movement *movement, const ArrangementPart *parts, size_t part_count, const ArrangementAssign *assign,
                                   size_t assign_count, const char *only_part, const char *run, char *message, size_t message_size);

#endif
