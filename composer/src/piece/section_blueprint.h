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
 * Writes to *out the section's blueprint with the rhythm of its accents in the bars that give no melody, rhythm or job (R-798), a copy of the blueprint when
 * the section has no accents. The basic idea's bars stay open when `own_motive` (the section brings a motive of its own).
 */
void piece_blueprint_accented(const PieceSection *section, const PlanMeter *meter, bool own_motive, GrowBlueprint *out);

/* The same on a blueprint in place: the open bars of `blueprint` take the section's accents' rhythm (nothing without accents). */
void piece_blueprint_accent(const PieceSection *section, const PlanMeter *meter, bool own_motive, GrowBlueprint *blueprint);

/*
 * Gives a blueprint section what the blueprint holds before it is composed: its chords bar by bar in the section's key, then its melody, bass and
 * inner voices (grow_blueprint_give_melody, grow_blueprint_give_voices). `id` is the section's node. With `first_key` (a connecting phrase, R-797) the bars
 * before the half are in it and the rest in `key`.
 */
PieceResult piece_blueprint_give(Plan *plan, const PieceRequest *request, const PieceSection *section, const SpelledKey *first_key, const SpelledKey *key, NodeId id,
                                 GrowRefusal *refusal);

#endif
