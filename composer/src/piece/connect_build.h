#ifndef URSATZ_COMPOSER_CONNECT_BUILD_H
#define URSATZ_COMPOSER_CONNECT_BUILD_H

#include <stddef.h>

#include <ursatz_composer/piece.h>

#include "harmony/connect_move.h"

/*
 * The chords of the connecting phrase at `index` of the request (R-797): its move (the section's, else the default of its region's relation),
 * its smoothness (the section's, else smooth) and its bars, planned from the key of the section before it to its own region's key. `regions`
 * are the request's resolved regions (piece_resolve_regions). PIECE_ERR_BAD_REQUEST with `message` when it cannot plan: the first section has
 * no section before it, the two keys are equal, or the move is refused between them.
 */
PieceResult piece_connect_chords(const PieceRequest *request, const PieceRegion *regions, size_t index, const KnowledgeSnapshot *knowledge,
                                 ConnectPlan *out, char *message, size_t size);

#endif
