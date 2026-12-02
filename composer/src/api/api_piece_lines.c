#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <plan/plan_edit.h>
#include <plan/plan_constraint.h>
#include <plan/plan_lines.h>
#include <ursatz_composer/given.h>
#include <ursatz_composer/harmony_chords.h>
#include <ursatz_composer/lines.h>

#include "api_piece.h"

/*
 * The lines of a piece request (R-840): written over the loop of a game loop (or the plan of a sized or compound form) after it is
 * composed, and over its ending. The ending is composed from the loop before its lines, so it is the same ending a piece without lines
 * has, then grafted into the loop with its lines and the lines written over it.
 */

PieceResult api_piece_write_lines(const PieceSpec *request, Plan *plan, unsigned long seed, Rational from, Rational to, LinesReport *report) {
    ComposerChords chords;
    if (!composer_chords_init(&chords, request->knowledge, NULL, 0)) {
        return PIECE_ERR_ALLOC;
    }
    PlanResult written = lines_write(plan, &request->lines, &chords, seed, from, to, report);
    if (written == PLAN_ERR_ALLOC) {
        return PIECE_ERR_ALLOC;
    }
    return written == PLAN_OK ? PIECE_OK : PIECE_ERR_BAD_REQUEST;
}

/* The inner voices the lines are written in: 11 to 28 (the layers), 31 and 32 (the harmony line and the counter-melody), 41 to 48 (the drums). */
static bool is_line_voice(int voice) {
    return (voice >= 11 && voice <= 28) || voice == 31 || voice == 32 || (voice >= 41 && voice <= 48);
}

#define STRIP_MAX 256

PieceResult api_piece_strip_lines(Plan *plan, PlanSpan within, bool drums_only) {
    for (int voice = 11; voice <= 48; voice++) {
        if (!is_line_voice(voice) || (drums_only && voice < 41)) {
            continue;
        }
        LaneSpanId ids[STRIP_MAX];
        size_t found = plan_lane_find(plan, PLAN_LANE_INNER_VOICE, voice, within, ids, STRIP_MAX);
        for (size_t i = 0; i < found && i < STRIP_MAX; i++) {
            if (plan_lane_span_remove(plan, ids[i]) != PLAN_OK) {
                return PIECE_ERR_BAD_REQUEST;
            }
        }
    }
    return PIECE_OK;
}

/* The sections of role ending of a plan, in node order. */
#define ENDING_SECTIONS_MAX 8

static size_t ending_sections(const Plan *plan, NodeId *out) {
    size_t count = 0;
    for (NodeId id = 1; id <= plan_node_count(plan) && count < ENDING_SECTIONS_MAX; id++) {
        if (plan_has_node(plan, id) && plan_node_kind(plan, id) == PLAN_NODE_SECTION && plan_section_has_role(plan, id, SECTION_ROLE_ENDING)) {
            out[count++] = id;
        }
    }
    return count;
}

PieceResult api_piece_compose_ending_lines(const PieceSpec *request, bool check, unsigned long seed, PieceMade *piece, Plan *bare) {
    PieceResult result = piece_build_ending(bare, &request->request, &piece->versions[1].plan);
    plan_destroy(bare);
    if (result == PIECE_OK) {
        result = api_piece_compose_version(request, check, seed + PIECE_ENDING_SEED_OFFSET, &piece->versions[1]);
    }
    if (result != PIECE_OK) {
        return result;
    }
    /* The ending again from the loop with its lines, each section of role ending given the composed ending's, in order. */
    Plan *rebuilt = NULL;
    result = piece_build_ending(piece->versions[0].plan, &request->request, &rebuilt);
    NodeId from_ids[ENDING_SECTIONS_MAX];
    NodeId to_ids[ENDING_SECTIONS_MAX];
    size_t from_count = result == PIECE_OK ? ending_sections(piece->versions[1].plan, from_ids) : 0;
    size_t to_count = result == PIECE_OK ? ending_sections(rebuilt, to_ids) : 0;
    if (result == PIECE_OK && (from_count != to_count || to_count == 0)) {
        result = PIECE_ERR_BAD_REQUEST;
    }
    for (size_t i = 0; result == PIECE_OK && i < to_count; i++) {
        if (plan_graft_section(rebuilt, to_ids[i], piece->versions[1].plan, from_ids[i]) != GIVEN_OK) {
            result = PIECE_ERR_BAD_REQUEST;
        }
    }
    if (result == PIECE_OK && plan_lines(piece->versions[0].plan) != NULL && plan_set_lines(rebuilt, plan_lines(piece->versions[0].plan)) != PLAN_OK) {
        result = PIECE_ERR_ALLOC;
    }
    if (result == PIECE_OK) {
        result = api_piece_write_lines(request, rebuilt, seed, plan_node_span(rebuilt, to_ids[0]).start, (Rational){0, 1}, NULL);
    }
    if (result == PIECE_OK) {
        plan_destroy(piece->versions[1].plan);
        piece->versions[1].plan = rebuilt;
    } else {
        plan_destroy(rebuilt);
    }
    return result;
}
