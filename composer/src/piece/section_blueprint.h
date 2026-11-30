#ifndef URSATZ_COMPOSER_SECTION_BLUEPRINT_H
#define URSATZ_COMPOSER_SECTION_BLUEPRINT_H

#include <stddef.h>

#include <ursatz_composer/grow_types.h>
#include <ursatz_composer/piece.h>

#include "grow/grow_internal.h"

/*
 * A game loop section filled by a blueprint (R-799): what the blueprint draws for the section in `key` at the run's seed (request->seed plus 64 for each
 * section before it, then grow_blueprint_draw's own + 9): each bar's rhythm, the idea motives after the basic idea and the basic motive when the
 * section brings none. PIECE_ERR_BAD_REQUEST, with the path and reason in `refusal`, when the blueprint cannot be drawn.
 */
PieceResult piece_blueprint_draw(const PieceRequest *request, const PieceSection *section, const SpelledKey *key, size_t index, GrowBlueprintDraw *out,
                                 GrowRefusal *refusal);

/*
 * Gives a blueprint section what the blueprint holds before it is composed: its chords bar by bar in the section's key, then its melody, bass and
 * inner voices (grow_blueprint_give_melody, grow_blueprint_give_voices). `id` is the section's node.
 */
PieceResult piece_blueprint_give(Plan *plan, const PieceRequest *request, const PieceSection *section, const SpelledKey *key, NodeId id,
                                 GrowRefusal *refusal);

#endif
