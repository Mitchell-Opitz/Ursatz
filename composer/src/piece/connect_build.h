#ifndef URSATZ_COMPOSER_CONNECT_BUILD_H
#define URSATZ_COMPOSER_CONNECT_BUILD_H

#include <stddef.h>

#include <ursatz_composer/piece.h>

#include "grow/grow_internal.h"
#include "harmony/connect_move.h"

/*
 * The chords of the connecting phrase at `index` of the request (R-797): its move (the section's, else the default of its region's relation),
 * its smoothness (the section's, else smooth) and its bars, planned from the key of the section before it to its own region's key. `regions`
 * are the request's resolved regions (piece_resolve_regions). PIECE_ERR_BAD_REQUEST with `message` when it cannot plan: the first section has
 * no section before it, the two keys are equal, or the move is refused between them.
 */
PieceResult piece_connect_chords(const PieceRequest *request, const PieceRegion *regions, size_t index, const KnowledgeSnapshot *knowledge,
                                 ConnectPlan *out, char *message, size_t size);

/*
 * The blueprint a connecting phrase is composed from (R-800), written into *out: every bar's chords the planner's (a bar of a given blueprint fill keeps
 * its own), each open bar's rhythm the section's accents' (piece_blueprint_accent); a common-tone move with rhythms in the two bars around the half
 * anchors the last onset of the first half and onset 0 of the second on the common pitch class (ConnectPlan.common, the first), in the octave nearest the
 * middle of the melody's default range; a chromatic move anchors the last onset of the first half on a note of X and onset 0 of the second on its
 * semitone neighbour in Y (the first pair of the planner's motion that moves a semitone). `section` may carry a blueprint (a blueprint fill, merged).
 */
PieceResult piece_connect_blueprint(const PieceSection *section, const ConnectPlan *plan, const PlanMeter *meter, GrowBlueprint *out);

#endif
