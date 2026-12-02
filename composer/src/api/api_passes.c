#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <model/core/rational.h>
#include <plan/plan_lines.h>
#include <theory/knowledge/knowledge_snapshot.h>
#include <plan/plan_lanes.h>
#include <realization/line.h>
#include <theory/markings/dynamics_rules.h>
#include <ursatz_composer/piece_perform.h>

#include "api_internal.h"
#include "api_passes.h"
#include "api_piece.h"
#include "structure/plan_util.h"

/*
 * The piece request member `passes` (R-845, docs/passes.md): {count, dynamics, lines, energy, peak}, and its resolution against the loop's lines.
 */

static UrsatzStatus refuse(UrsatzError *error, const char *base, const char *tail, const char *message) {
    char path[128];
    snprintf(path, sizeof(path), "%.48s/passes%s", base, tail);
    return api_fail(error, URSATZ_ERR_REQUEST, path, "%s", message);
}

/* A line id the request may name: melody, bass, inner-<voice> 1 to 63, or one of the twelve roles. */
static bool line_is_known(const char *line) {
    LineRole role;
    if (line_role_from_name(line, &role)) {
        return true;
    }
    int voice = 0;
    char tail = 0;
    return sscanf(line, "inner-%d%c", &voice, &tail) == 1 && voice >= 1 && voice <= 63;
}

static bool whole(const cJSON *item, int minimum, int maximum, int *out) {
    if (!cJSON_IsNumber(item) || item->valuedouble != (double)(int)item->valuedouble || item->valuedouble < minimum ||
        item->valuedouble > maximum) {
        return false;
    }
    *out = (int)item->valuedouble;
    return true;
}

static UrsatzStatus read_row(const cJSON *item, size_t index, PassesRequest *out, UrsatzError *error) {
    char tail[48];
    snprintf(tail, sizeof(tail), "/lines/%zu", index);
    if (!cJSON_IsObject(item)) {
        return refuse(error, out->base, tail, "a row is {\"line\", \"plays\", \"intro\", \"ending\", \"octave\"}");
    }
    ApiPassesRow *row = &out->rows[out->row_count];
    memset(row, 0, sizeof(*row));
    row->intro = true;
    row->ending = true;
    for (const cJSON *member = item->child; member != NULL; member = member->next) {
        if (strcmp(member->string, "line") != 0 && strcmp(member->string, "plays") != 0 && strcmp(member->string, "intro") != 0 &&
            strcmp(member->string, "ending") != 0 && strcmp(member->string, "octave") != 0) {
            char path[64];
            snprintf(path, sizeof(path), "%s/%.12s", tail, member->string);
            return refuse(error, out->base, path, "a row takes line, plays, intro, ending and octave");
        }
    }
    const cJSON *line = cJSON_GetObjectItemCaseSensitive(item, "line");
    snprintf(tail, sizeof(tail), "/lines/%zu/line", index);
    if (!cJSON_IsString(line) || strlen(line->valuestring) >= sizeof(row->line) || !line_is_known(line->valuestring)) {
        return refuse(error, out->base, tail,
                      "line is a line id (melody, bass, inner-<voice>) or a line role (counter-melody, harmony-line, chords, pad, "
                      "accompaniment, drums, ...)");
    }
    snprintf(row->line, sizeof(row->line), "%s", line->valuestring);
    const cJSON *plays = cJSON_GetObjectItemCaseSensitive(item, "plays");
    if (plays != NULL && !cJSON_IsNull(plays)) {
        snprintf(tail, sizeof(tail), "/lines/%zu/plays", index);
        if (!cJSON_IsArray(plays) || cJSON_GetArraySize(plays) > out->count) {
            return refuse(error, out->base, tail, "plays is the passes the line plays in, distinct numbers from 1 to count");
        }
        const cJSON *entry;
        cJSON_ArrayForEach(entry, plays) {
            int pass = 0;
            if (!whole(entry, 1, out->count, &pass) || (row->plays & (1u << (pass - 1))) != 0) {
                return refuse(error, out->base, tail, "plays is the passes the line plays in, distinct numbers from 1 to count");
            }
            row->plays |= 1u << (pass - 1);
        }
        row->has_plays = true;
    }
    const char *const flags[] = {"intro", "ending"};
    bool *const targets[] = {&row->intro, &row->ending};
    for (int f = 0; f < 2; f++) {
        const cJSON *flag = cJSON_GetObjectItemCaseSensitive(item, flags[f]);
        if (flag != NULL && !cJSON_IsNull(flag)) {
            snprintf(tail, sizeof(tail), "/lines/%zu/%s", index, flags[f]);
            if (!cJSON_IsBool(flag)) {
                return refuse(error, out->base, tail, "intro and ending are true or false");
            }
            *targets[f] = cJSON_IsTrue(flag);
        }
    }
    const cJSON *octave = cJSON_GetObjectItemCaseSensitive(item, "octave");
    if (octave != NULL && !cJSON_IsNull(octave)) {
        snprintf(tail, sizeof(tail), "/lines/%zu/octave", index);
        if (!cJSON_IsArray(octave) || cJSON_GetArraySize(octave) != out->count) {
            return refuse(error, out->base, tail, "octave is one of -1, 0 and 1 for each pass");
        }
        int pass = 0;
        const cJSON *entry;
        cJSON_ArrayForEach(entry, octave) {
            if (!whole(entry, -1, 1, &row->octave[pass++])) {
                return refuse(error, out->base, tail, "octave is one of -1, 0 and 1 for each pass");
            }
        }
        if (strcmp(row->line, "drums") == 0) {
            return refuse(error, out->base, tail, "drums have no octave");
        }
        row->has_octave = true;
    }
    out->row_count++;
    return URSATZ_OK;
}

UrsatzStatus api_read_passes(const cJSON *root, const char *base, bool sized, PassesRequest *out, bool *given, UrsatzError *error) {
    *given = false;
    memset(out, 0, sizeof(*out));
    snprintf(out->base, sizeof(out->base), "%s", base);
    const cJSON *passes = cJSON_GetObjectItemCaseSensitive(root, "passes");
    if (passes == NULL || cJSON_IsNull(passes)) {
        return URSATZ_OK;
    }
    if (sized) {
        return refuse(error, base, "", "passes play a game loop's body");
    }
    if (!cJSON_IsObject(passes)) {
        return refuse(error, base, "", "passes is {\"count\", \"dynamics\", \"lines\", \"energy\", \"peak\"}");
    }
    for (const cJSON *member = passes->child; member != NULL; member = member->next) {
        if (strcmp(member->string, "count") != 0 && strcmp(member->string, "dynamics") != 0 && strcmp(member->string, "lines") != 0 &&
            strcmp(member->string, "energy") != 0 && strcmp(member->string, "peak") != 0) {
            char tail[48];
            snprintf(tail, sizeof(tail), "/%.40s", member->string);
            return refuse(error, base, tail, "passes takes count, dynamics, lines, energy and peak");
        }
    }
    if (!whole(cJSON_GetObjectItemCaseSensitive(passes, "count"), 2, PLAN_PASSES_MAX, &out->count)) {
        return refuse(error, base, "/count", "count is the number of passes of the body, 2 to 4");
    }
    const cJSON *dynamics = cJSON_GetObjectItemCaseSensitive(passes, "dynamics");
    if (dynamics != NULL && !cJSON_IsNull(dynamics)) {
        if (!cJSON_IsArray(dynamics) || cJSON_GetArraySize(dynamics) != out->count) {
            return refuse(error, base, "/dynamics", "dynamics is one of pp, p, mp, mf, f and ff for each pass");
        }
        int pass = 0;
        const cJSON *entry;
        cJSON_ArrayForEach(entry, dynamics) {
            int level = cJSON_IsString(entry) ? standard_markings_dynamic_level(entry->valuestring) : 0;
            if (level == 0) {
                return refuse(error, base, "/dynamics", "dynamics is one of pp, p, mp, mf, f and ff for each pass");
            }
            out->dynamics[pass++] = level;
        }
        out->has_dynamics = true;
    }
    const cJSON *lines = cJSON_GetObjectItemCaseSensitive(passes, "lines");
    if (lines != NULL && !cJSON_IsNull(lines)) {
        if (!cJSON_IsArray(lines) || cJSON_GetArraySize(lines) > API_PASSES_ROWS_MAX) {
            return refuse(error, base, "/lines", "lines is up to 32 rows of {\"line\", \"plays\", \"intro\", \"ending\", \"octave\"}");
        }
        const cJSON *entry;
        cJSON_ArrayForEach(entry, lines) {
            UrsatzStatus status = read_row(entry, out->row_count, out, error);
            if (status != URSATZ_OK) {
                return status;
            }
        }
    }
    const cJSON *energy = cJSON_GetObjectItemCaseSensitive(passes, "energy");
    if (energy != NULL && !cJSON_IsNull(energy)) {
        if (!cJSON_IsString(energy) || (strcmp(energy->valuestring, "rise") != 0 && strcmp(energy->valuestring, "hold") != 0 &&
                                        strcmp(energy->valuestring, "fall") != 0 && strcmp(energy->valuestring, "peak") != 0)) {
            return refuse(error, base, "/energy", "energy is \"rise\", \"hold\", \"fall\" or \"peak\"");
        }
        snprintf(out->energy, sizeof(out->energy), "%s", energy->valuestring);
    }
    const cJSON *peak = cJSON_GetObjectItemCaseSensitive(passes, "peak");
    if (peak != NULL && !cJSON_IsNull(peak)) {
        if (!whole(peak, 1, PLAN_PASSES_MAX, &out->peak)) {
            return refuse(error, base, "/peak", "peak is the number of a pass");
        }
    }
    if (strcmp(out->energy, "peak") == 0 && (out->peak < (out->count + 2) / 2 || out->peak > out->count - 1)) {
        char message[96];
        snprintf(message, sizeof(message), "peak is a pass from %d to %d for %d passes", (out->count + 2) / 2, out->count - 1, out->count);
        return refuse(error, base, "/peak", out->count < 3 ? "a peak needs at least 3 passes" : message);
    }
    if (strcmp(out->energy, "peak") != 0 && out->peak != 0) {
        return refuse(error, base, "/peak", "peak goes with energy \"peak\"");
    }
    *given = true;
    return URSATZ_OK;
}

/* ------------------------------------------------------------- resolution */

typedef struct {
    bool melody, bass;
    uint64_t voices;
} LoopLines;

/* The lines the loop has: the melody, the bass, and each inner voice with a lane span or a row of the lines table. */
static LoopLines loop_lines(const Plan *loop) {
    LoopLines lines = {true, true, 0};
    const PlanLines *table = plan_lines(loop);
    for (size_t i = 0; table != NULL && i < table->count; i++) {
        lines.voices |= (uint64_t)1 << table->lines[i].voice;
    }
    for (LaneSpanId id = 1; id <= plan_lane_span_count(loop); id++) {
        int voice = plan_has_lane_span(loop, id) && plan_lane_span_lane(loop, id) == PLAN_LANE_INNER_VOICE ? plan_lane_span_voice(loop, id) : 0;
        if (voice >= 1 && voice <= 63) {
            lines.voices |= (uint64_t)1 << voice;
        }
    }
    return lines;
}

typedef struct {
    bool melody, bass;
    uint64_t voices; /* bit v: inner voice v */
} Target;

static bool refused(ApiPassesRefusal *refusal, const PassesRequest *request, size_t row, const char *format, const char *name) {
    snprintf(refusal->path, sizeof(refusal->path), "%.48s/passes/lines/%zu/line", request->base, row);
    snprintf(refusal->message, sizeof(refusal->message), format, name);
    return false;
}

static bool target_of(const PassesRequest *request, size_t row, const Plan *loop, Target *out, ApiPassesRefusal *refusal) {
    const char *line = request->rows[row].line;
    const PlanLines *table = plan_lines(loop);
    memset(out, 0, sizeof(*out));
    int voice = 0;
    char tail = 0;
    if (strcmp(line, "melody") == 0) {
        out->melody = true;
    } else if (strcmp(line, "bass") == 0) {
        out->bass = true;
    } else if (sscanf(line, "inner-%d%c", &voice, &tail) == 1) {
        bool named = voice <= 8;
        for (size_t i = 0; table != NULL && i < table->count; i++) {
            named = named || table->lines[i].voice == voice;
        }
        if (!named) {
            return refused(refusal, request, row, "the loop has no line '%s'", line);
        }
        out->voices = (uint64_t)1 << voice;
    } else {
        for (size_t i = 0; table != NULL && i < table->count; i++) {
            if (strcmp(table->lines[i].role, line) == 0) {
                out->voices |= (uint64_t)1 << table->lines[i].voice;
            }
        }
        if (strcmp(line, "chords") == 0 || strcmp(line, "accompaniment") == 0) {
            out->voices |= 0x1FEu; /* the accompaniment's voices 1 to 8 */
        }
        if (out->voices == 0) {
            return refused(refusal, request, row, "the loop has no %s line", line);
        }
    }
    return true;
}

static bool is_drums(const PlanLines *table, const Target *target) {
    for (size_t i = 0; table != NULL && i < table->count; i++) {
        if ((target->voices & ((uint64_t)1 << table->lines[i].voice)) != 0 && strcmp(table->lines[i].role, "drums") == 0) {
            return true;
        }
    }
    return false;
}

static void clear(PlanPassArrangement *arrangement, const Target *target) {
    if (target->melody) {
        arrangement->melody_rest = false;
        arrangement->melody_octave = 0;
    }
    if (target->bass) {
        arrangement->bass_rest = false;
        arrangement->bass_octave = 0;
    }
    arrangement->rest &= ~target->voices;
    arrangement->up &= ~target->voices;
    arrangement->down &= ~target->voices;
}

static void rest(PlanPassArrangement *arrangement, const Target *target) {
    arrangement->melody_rest = arrangement->melody_rest || target->melody;
    arrangement->bass_rest = arrangement->bass_rest || target->bass;
    arrangement->rest |= target->voices;
}

static void move(PlanPassArrangement *arrangement, const Target *target, int octave) {
    if (target->melody) {
        arrangement->melody_octave = octave;
    }
    if (target->bass) {
        arrangement->bass_octave = octave;
    }
    if (octave > 0) {
        arrangement->up |= target->voices;
    } else if (octave < 0) {
        arrangement->down |= target->voices;
    }
}

/* The dynamics of a rising loop of 2, 3 and 4 passes (R-846): mf f; mp mf f; mp mf f ff. */
static const int RISE_DYNAMICS[PLAN_PASSES_MAX + 1][PLAN_PASSES_MAX] = {{0}, {0}, {4, 5}, {3, 4, 5}, {3, 4, 5, 6}};

/* The rising loop pass `k` (1 to n) and the length `n` of the rise that pass k of the energy plays; false for hold, which plays every line at mf. */
static bool shape_of(const PassesRequest *request, int pass, int *k, int *n) {
    int count = request->count;
    if (strcmp(request->energy, "hold") == 0) {
        return false;
    }
    if (strcmp(request->energy, "fall") == 0) {
        *k = count - pass;
        *n = count;
    } else if (strcmp(request->energy, "peak") == 0) {
        *n = request->peak;
        *k = pass + 1 <= request->peak ? pass + 1 : 2 * request->peak - (pass + 1);
    } else {
        *k = pass + 1;
        *n = count;
    }
    return true;
}

static int enter_pass(const ArrangementRole *body, const char *role) {
    for (size_t i = 0; body != NULL && i < body->enter_count; i++) {
        if (strcmp(body->enter[i].role, role) == 0) {
            return body->enter[i].pass;
        }
    }
    return 1; /* a role the body entry does not name enters at once */
}

static bool intro_rests(const ArrangementRole *intro, const char *role) {
    for (size_t i = 0; intro != NULL && i < intro->rest_count; i++) {
        if (strcmp(intro->rests[i], role) == 0) {
            return true;
        }
    }
    return false;
}

/* The role of a line of the loop: -2 the melody, -1 the bass, 1 to 63 an inner voice (its row of the lines table, else accompaniment). */
static const char *role_of(const PlanLines *table, int line) {
    if (line == -2 || line == -1) {
        return line == -2 ? "melody" : "bass";
    }
    for (size_t i = 0; table != NULL && i < table->count; i++) {
        if (table->lines[i].voice == line) {
            return table->lines[i].role;
        }
    }
    return "accompaniment";
}

static void rest_line(PlanPassArrangement *arrangement, int line) {
    if (line == -2) {
        arrangement->melody_rest = true;
    } else if (line == -1) {
        arrangement->bass_rest = true;
    } else {
        arrangement->rest |= (uint64_t)1 << line;
    }
}

/*
 * The arrangement of the energy (R-846 (2)) on every line the loop has: a line plays from the pass its role enters in (min(enter, n) <= k in the
 * rising pass k of n), the intro rests the intro entry's roles, the ending plays the last pass's lines, and the dynamic of each pass is the energy's
 * unless the request gives them; the intro takes the first pass's, the ending the last pass's.
 */
static void arrange_by_energy(const PassesRequest *request, const KnowledgeSnapshot *knowledge, const Plan *loop, PlanPasses *out) {
    const ArrangementRole *body = knowledge_snapshot_arrangement_role(knowledge, "body");
    const ArrangementRole *intro = knowledge_snapshot_arrangement_role(knowledge, "intro");
    LoopLines lines = loop_lines(loop);
    const PlanLines *table = plan_lines(loop);
    for (int pass = 0; pass < request->count; pass++) {
        int k = 0;
        int n = 0;
        bool shaped = shape_of(request, pass, &k, &n);
        out->rows[pass].dynamic = request->has_dynamics ? request->dynamics[pass] : shaped ? RISE_DYNAMICS[n][k - 1] : 4;
        for (int line = -2; line < 64; line++) {
            bool has = line == -2 ? lines.melody : line == -1 ? lines.bass : line > 0 && ((lines.voices >> line) & 1u) != 0;
            if (!has) {
                continue;
            }
            const char *role = role_of(table, line);
            int enter = enter_pass(body, role);
            if (shaped && (enter < n ? enter : n) > k) {
                rest_line(&out->rows[pass], line); /* it has not entered yet */
            }
            if (pass == 0 && intro_rests(intro, role)) {
                rest_line(&out->intro, line);
            }
        }
    }
    out->intro.dynamic = out->rows[0].dynamic;
    out->ending = out->rows[request->count - 1];
}

PieceResult api_passes_resolve(const PassesRequest *request, const KnowledgeSnapshot *knowledge, const Plan *loop, PlanPasses *loop_out,
                               PlanPasses *ending_out, ApiPassesRefusal *refusal) {
    memset(loop_out, 0, sizeof(*loop_out));
    memset(ending_out, 0, sizeof(*ending_out));
    memset(refusal, 0, sizeof(*refusal));
    loop_out->count = request->count;
    arrange_by_energy(request, knowledge, loop, loop_out);
    for (size_t r = 0; r < request->row_count; r++) {
        const ApiPassesRow *row = &request->rows[r];
        Target target;
        if (!target_of(request, r, loop, &target, refusal)) {
            return PIECE_ERR_BAD_REQUEST;
        }
        if (row->has_octave && is_drums(plan_lines(loop), &target)) {
            refused(refusal, request, r, "'%s' is drums, which have no octave", row->line);
            return PIECE_ERR_BAD_REQUEST;
        }
        /* a later row for the same line replaces the earlier one */
        clear(&loop_out->intro, &target);
        clear(&loop_out->ending, &target);
        if (!row->intro) {
            rest(&loop_out->intro, &target);
        }
        if (!row->ending) {
            rest(&loop_out->ending, &target);
        }
        for (int pass = 0; pass < request->count; pass++) {
            clear(&loop_out->rows[pass], &target);
            if (row->has_plays && (row->plays & (1u << pass)) == 0) {
                rest(&loop_out->rows[pass], &target);
            }
            if (row->has_octave) {
                move(&loop_out->rows[pass], &target, row->octave[pass]);
            }
        }
    }
    ending_out->count = 1;
    ending_out->intro = loop_out->intro;
    ending_out->rows[0] = loop_out->rows[request->count - 1];
    ending_out->ending = loop_out->ending;
    return PIECE_OK;
}

/* ------------------------------------------------------------- rendering */

PlanExportResult api_piece_render_plan(const Plan *plan, RenderedPlan *out, PlanExportError *error) {
    if (plan_passes(plan) == NULL) {
        return plan_export_render(plan, out, error);
    }
    PiecePerformance performance;
    PieceResult performed = piece_perform_passes(plan, &performance);
    if (performed != PIECE_OK) {
        if (error != NULL) {
            snprintf(error->message, sizeof(error->message), "the plan's passes cannot be performed (%s)", piece_result_name(performed));
        }
        return performed == PIECE_ERR_ALLOC ? PLAN_EXPORT_ERR_ALLOC : PLAN_EXPORT_ERR_NOT_REPRESENTABLE;
    }
    PlanExportResult result = plan_export_render(performance.plan, out, error);
    piece_performance_destroy(&performance);
    return result;
}

/* ------------------------------------------------------------- the response */

static bool add_line_ids(cJSON *array, const LoopLines *lines, bool melody, bool bass, uint64_t voices, bool want) {
    if (lines->melody && melody == want && !cJSON_AddItemToArray(array, cJSON_CreateString("melody"))) {
        return false;
    }
    if (lines->bass && bass == want && !cJSON_AddItemToArray(array, cJSON_CreateString("bass"))) {
        return false;
    }
    for (int v = 1; v < 64; v++) {
        char id[16];
        snprintf(id, sizeof(id), "inner-%d", v);
        if ((lines->voices & ((uint64_t)1 << v)) != 0 && (((voices >> v) & 1u) != 0) == want && !cJSON_AddItemToArray(array, cJSON_CreateString(id))) {
            return false;
        }
    }
    return true;
}

static bool add_octave(cJSON *array, const char *line, int by) {
    cJSON *item = cJSON_CreateObject();
    return item != NULL && cJSON_AddStringToObject(item, "line", line) != NULL && cJSON_AddNumberToObject(item, "by", by) != NULL &&
           cJSON_AddItemToArray(array, item);
}

/* {"dynamic"?, "rests": [...]} of the intro or the ending, and the pass row's "plays", "rests" and "octave" beside it. */
static bool add_arrangement(cJSON *object, const PlanPassArrangement *arrangement, const LoopLines *lines, bool row) {
    cJSON *rests = cJSON_CreateArray();
    cJSON *plays = row ? cJSON_CreateArray() : NULL;
    cJSON *octave = row ? cJSON_CreateArray() : NULL;
    bool ok = rests != NULL && (!row || (plays != NULL && octave != NULL));
    const char *word = standard_markings_dynamic_word(arrangement->dynamic);
    ok = ok && (word == NULL || cJSON_AddStringToObject(object, "dynamic", word) != NULL);
    ok = ok && add_line_ids(rests, lines, arrangement->melody_rest, arrangement->bass_rest, arrangement->rest, true);
    if (row) {
        ok = ok && add_line_ids(plays, lines, arrangement->melody_rest, arrangement->bass_rest, arrangement->rest, false);
        if (ok && lines->melody && arrangement->melody_octave != 0) {
            ok = add_octave(octave, "melody", arrangement->melody_octave);
        }
        if (ok && lines->bass && arrangement->bass_octave != 0) {
            ok = add_octave(octave, "bass", arrangement->bass_octave);
        }
        for (int v = 1; ok && v < 64; v++) {
            char id[16];
            snprintf(id, sizeof(id), "inner-%d", v);
            if (((arrangement->up >> v) & 1u) != 0 || ((arrangement->down >> v) & 1u) != 0) {
                ok = add_octave(octave, id, ((arrangement->up >> v) & 1u) != 0 ? 1 : -1);
            }
        }
    }
    ok = ok && cJSON_AddItemToObject(object, "rests", rests);
    if (ok) {
        rests = NULL;
    }
    if (row) {
        ok = ok && cJSON_AddItemToObject(object, "plays", plays);
        plays = ok ? NULL : plays;
        ok = ok && cJSON_AddItemToObject(object, "octave", octave);
        octave = ok ? NULL : octave;
    }
    cJSON_Delete(rests);
    cJSON_Delete(plays);
    cJSON_Delete(octave);
    return ok;
}

cJSON *api_passes_json(const PieceSpec *request, const PieceMade *piece) {
    const Plan *loop = piece->versions[0].plan;
    const PlanPasses *passes = loop != NULL ? plan_passes(loop) : NULL;
    Rational start;
    Rational end;
    if (passes == NULL || !api_piece_loop_region(loop, &start, &end)) {
        return NULL;
    }
    LoopLines lines = loop_lines(loop);
    /* the passes are played one after another, each as long as the loop's sections: the loop region splits evenly */
    Rational span;
    Rational length;
    if (rational_sub(end, start, &span) != RATIONAL_OK || rational_div_int(span, passes->count, &length) != RATIONAL_OK) {
        return NULL;
    }
    cJSON *object = cJSON_CreateObject();
    cJSON *intro = cJSON_CreateObject();
    cJSON *rows = cJSON_CreateArray();
    cJSON *ending = cJSON_CreateObject();
    bool ok = object != NULL && intro != NULL && rows != NULL && ending != NULL && cJSON_AddNumberToObject(object, "count", passes->count) != NULL &&
              add_arrangement(intro, &passes->intro, &lines, false) && add_arrangement(ending, &passes->ending, &lines, false);
    for (int p = 0; ok && p < passes->count; p++) {
        Rational offset;
        Rational from;
        Rational to;
        if (rational_mul_int(length, p, &offset) != RATIONAL_OK || rational_add(start, offset, &from) != RATIONAL_OK ||
            rational_add(from, length, &to) != RATIONAL_OK) {
            ok = false;
            break;
        }
        cJSON *row = cJSON_CreateObject();
        ok = row != NULL && cJSON_AddNumberToObject(row, "pass", p + 1) != NULL && cJSON_AddItemToObject(row, "start", api_piece_time_json(from)) &&
             cJSON_AddItemToObject(row, "end", api_piece_time_json(to)) && api_piece_loop_texts(request, row) &&
             add_arrangement(row, &passes->rows[p], &lines, true) && cJSON_AddItemToArray(rows, row);
        if (!ok) {
            cJSON_Delete(row);
        }
    }
    ok = ok && cJSON_AddItemToObject(object, "intro", intro);
    intro = ok ? NULL : intro;
    ok = ok && cJSON_AddItemToObject(object, "rows", rows);
    rows = ok ? NULL : rows;
    ok = ok && cJSON_AddItemToObject(object, "ending", ending);
    ending = ok ? NULL : ending;
    ok = ok && api_passes_add_intensity(request, loop, lines.voices, object);
    if (!ok) {
        cJSON_Delete(intro);
        cJSON_Delete(rows);
        cJSON_Delete(ending);
        cJSON_Delete(object);
        return NULL;
    }
    return object;
}
