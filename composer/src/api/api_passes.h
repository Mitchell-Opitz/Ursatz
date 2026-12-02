#ifndef URSATZ_COMPOSER_API_PASSES_H
#define URSATZ_COMPOSER_API_PASSES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cJSON.h>

#include <plan/plan.h>
#include <theory/knowledge/knowledge_snapshot.h>
#include <plan/plan_passes.h>
#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/export.h>
#include <ursatz_composer/render.h>
#include <ursatz_composer/piece.h>

/*
 * The passes of a game loop (R-845, docs/passes.md): the piece request's `passes`, read, then resolved against the lines of the composed loop
 * into the plan member the performance reads (library/plan/plan_passes.h).
 */

#define API_PASSES_ROWS_MAX 32
#define API_PASSES_LINE_MAX 40

/* One row of `lines`: a line (an id, or a role for every line of that role) and what it does in each pass. */
typedef struct {
    char line[API_PASSES_LINE_MAX];
    bool has_plays;
    unsigned plays; /* bit p - 1: plays in pass p; read when has_plays */
    bool intro, ending; /* plays in the intro, in the ending (default true) */
    bool has_octave;
    int octave[PLAN_PASSES_MAX]; /* -1, 0 or 1 by pass */
} ApiPassesRow;

typedef struct {
    int count; /* 2 to PLAN_PASSES_MAX */
    bool has_dynamics;
    int dynamics[PLAN_PASSES_MAX]; /* 1 pp to 6 ff */
    size_t row_count;
    ApiPassesRow rows[API_PASSES_ROWS_MAX];
    char energy[8]; /* "rise", "hold", "fall", "peak", or "" for rise */
    int peak;       /* the pass of energy "peak", from (count + 2) / 2 to count - 1; 0 for none */
    char base[48];  /* the request's JSON Pointer, which a refusal's path starts with */
} PassesRequest;

/* Where and why a request's passes were refused once the loop's lines were known. */
typedef struct {
    char path[96];
    char message[200];
} ApiPassesRefusal;

/*
 * Reads the piece request member `passes` of `root` (base is the request's JSON Pointer): absent or null is not given. A sized form refuses
 * it ("passes play a game loop's body"); refusals are at "<base>/passes/...".
 */
UrsatzStatus api_read_passes(const cJSON *root, const char *base, bool sized, PassesRequest *out, bool *given, UrsatzError *error);

/*
 * Resolves the request against the lines of `loop` (its lines table, the melody and the bass; a role names every line of the table with it,
 * the roles chords and accompaniment also the voices 1 to 8) into the loop's passes and the passes of the ending version built from it: count
 * 1, its row the loop's last, the loop's intro and ending. A line no row names plays as the energy says (R-846): from the pass its role enters in
 * (the body entry of the K7 arrangement roles), the intro resting the intro entry's roles, the dynamics the energy's unless the request gives them.
 * PIECE_ERR_BAD_REQUEST, with the reason in *refusal, for a line the loop does not have or an octave on drums.
 */
PieceResult api_passes_resolve(const PassesRequest *request, const KnowledgeSnapshot *knowledge, const Plan *loop, PlanPasses *loop_out,
                               PlanPasses *ending_out, ApiPassesRefusal *refusal);

/*
 * plan_export_render on the plan, or, when the plan has passes, on the performance piece_perform_passes makes of it (destroyed after the render,
 * which holds its own copy). Every API render of a piece plan goes through it (R-845). *error may be NULL; a plan whose passes cannot be
 * performed is PLAN_EXPORT_ERR_NOT_REPRESENTABLE.
 */
PlanExportResult api_piece_render_plan(const Plan *plan, RenderedPlan *out, PlanExportError *error);

#endif
