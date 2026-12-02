#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <analysis/dimension/dimension.h>
#include <model/core/rational.h>
#include <plan/plan_constraint.h>
#include <plan/plan_lanes.h>
#include <plan/plan_lines.h>
#include <ursatz_composer/piece_perform.h>

#include "api_internal.h"
#include "api_passes.h"
#include "api_piece.h"

/*
 * The intensity of a game loop's passes (R-846 (3)): the measure DIMENSION_INTENSITY gives the notes the performance plays in the intro, in each pass
 * and section, and in the ending, with the request's `intensity` weights; and whether the rows follow the energy (R-846 (4)).
 */

typedef struct {
    NodeId node;
    NodeId source;
    PlanSpan span;
    Rational end;
    SectionRole role;
    int dynamic;
} Played;

typedef struct {
    bool has;
    Rational value;
} Measure;

typedef struct {
    const Plan *plan;      /* the performed plan */
    const Plan *loop;      /* the composed loop, whose lines table and section names the performance has */
    const Played *played;
    size_t played_count;
    unsigned weights[DIMENSION_COUNT];
    Rational beat;
    uint64_t voices;       /* the inner voices the loop has */
} Measuring;

static int level_at(const Measuring *m, Rational onset) {
    for (size_t i = 0; i < m->played_count; i++) {
        if (rational_cmp(onset, m->played[i].span.start) >= 0 && rational_cmp(onset, m->played[i].end) < 0) {
            return m->played[i].dynamic;
        }
    }
    return 0;
}

static bool voice_is_drums(const Plan *plan, int voice) {
    const PlanLines *table = plan_lines(plan);
    for (size_t i = 0; table != NULL && i < table->count; i++) {
        if (table->lines[i].voice == voice) {
            return strcmp(table->lines[i].role, "drums") == 0;
        }
    }
    return false;
}

/* The measure of the notes of the performance from `from` to `to`. */
static Measure measure_span(const Measuring *m, Rational from, Rational to) {
    Measure result = {false, {0, 1}};
    Rational length;
    PlanSpan range = {from, {0, 1}};
    if (rational_sub(to, from, &length) != RATIONAL_OK || length.num <= 0) {
        return result;
    }
    range.length = length;
    size_t capacity = 0;
    size_t count = 0;
    DimensionNote *notes = NULL;
    for (int line = -2; line < 64; line++) {
        PlanLaneKind lane = line == -2 ? PLAN_LANE_MELODY : line == -1 ? PLAN_LANE_BASS : PLAN_LANE_INNER_VOICE;
        int voice = line > 0 ? line : 0;
        if (line == 0 || (line > 0 && ((m->voices >> line) & 1u) == 0)) {
            continue;
        }
        size_t found = plan_lane_find(m->plan, lane, voice, range, NULL, 0);
        LaneSpanId *ids = found ? calloc(found, sizeof(*ids)) : NULL;
        if (found && !ids) {
            free(notes);
            return result;
        }
        plan_lane_find(m->plan, lane, voice, range, ids, found);
        bool drums = line > 0 && voice_is_drums(m->loop, voice);
        for (size_t s = 0; s < found; s++) {
            PlanSpan note_span = plan_lane_span_span(m->plan, ids[s]);
            const PlanNotes *payload = &plan_lane_span_payload(m->plan, ids[s])->notes;
            for (size_t n = 0; n < payload->note_count; n++) {
                Rational onset;
                Rational relative;
                if (rational_add(note_span.start, payload->notes[n].offset, &onset) != RATIONAL_OK ||
                    rational_sub(onset, from, &relative) != RATIONAL_OK || relative.num < 0 || rational_cmp(onset, to) >= 0) {
                    continue;
                }
                if (count == capacity) {
                    size_t grown = capacity ? capacity * 2 : 512;
                    DimensionNote *bigger = realloc(notes, grown * sizeof(*notes));
                    if (!bigger) {
                        free(ids);
                        free(notes);
                        return result;
                    }
                    notes = bigger;
                    capacity = grown;
                }
                notes[count].onset = relative;
                notes[count].duration = payload->notes[n].duration;
                notes[count].pitch = payload->notes[n].midi;
                notes[count].dynamic = level_at(m, onset);
                notes[count].percussion = drums;
                count++;
            }
        }
        free(ids);
    }
    DimensionSpan span = {notes, count, length, m->beat, false, 0, NULL, m->weights};
    result.has = count > 0 && dimension_measure(DIMENSION_INTENSITY, &span, &result.value) == DIMENSION_OK;
    free(notes);
    return result;
}

static cJSON *measure_json(Measure measure) {
    if (!measure.has) {
        return cJSON_CreateNull();
    }
    cJSON *object = cJSON_CreateObject();
    if (!object || !cJSON_AddNumberToObject(object, "numerator", (double)measure.value.num) ||
        !cJSON_AddNumberToObject(object, "denominator", (double)measure.value.den)) {
        cJSON_Delete(object);
        return NULL;
    }
    return object;
}

static bool add_measure(cJSON *object, Measure measure) {
    return cJSON_AddItemToObject(object, "intensity", measure_json(measure));
}

/* The span of the played sections with the roles from `first` to `last` (intro and ending), false when there is none. */
static bool span_of_role(const Measuring *m, SectionRole role, Rational *from, Rational *to) {
    bool found = false;
    for (size_t i = 0; i < m->played_count; i++) {
        if (m->played[i].role != role) {
            continue;
        }
        if (!found || rational_cmp(m->played[i].span.start, *from) < 0) {
            *from = m->played[i].span.start;
        }
        if (!found || rational_cmp(m->played[i].end, *to) > 0) {
            *to = m->played[i].end;
        }
        found = true;
    }
    return found;
}

/* Whether the rows' measures follow the energy: rising strictly, falling strictly, all equal, or rising strictly to the peak and falling strictly after it. */
static bool follows(const char *energy, int peak, const Measure *rows, int count) {
    for (int i = 0; i < count; i++) {
        if (!rows[i].has) {
            return false;
        }
    }
    for (int i = 0; i + 1 < count; i++) {
        int order = rational_cmp(rows[i + 1].value, rows[i].value);
        bool ok = strcmp(energy, "hold") == 0   ? order == 0
                  : strcmp(energy, "fall") == 0 ? order < 0
                  : strcmp(energy, "peak") == 0 ? (i < peak - 1 ? order > 0 : order < 0)
                                                : order > 0;
        if (!ok) {
            return false;
        }
    }
    return true;
}

bool api_passes_add_intensity(const PieceSpec *request, const Plan *loop, uint64_t voices, cJSON *passes) {
    PiecePerformance performance;
    const PlanPasses *plan_passes_member = plan_passes(loop);
    if (plan_passes_member == NULL || piece_perform_passes(loop, &performance) != PIECE_OK) {
        return false;
    }
    Played played[PIECE_PERFORMED_MAX];
    for (size_t i = 0; i < performance.section_count; i++) {
        NodeId node = performance.sections[i].node;
        const SectionDescription *section = plan_node_section(performance.plan, node);
        played[i].node = node;
        played[i].source = performance.sections[i].source;
        played[i].span = plan_node_span(performance.plan, node);
        played[i].role = section->has_role ? section->role : SECTION_ROLE_MATERIAL;
        played[i].dynamic = section->dynamic;
        if (plan_span_end(played[i].span, &played[i].end) != PLAN_OK) {
            piece_performance_destroy(&performance);
            return false;
        }
    }
    Measuring measuring = {performance.plan, loop, played, performance.section_count, {0}, {1, (long long)request->request.meter.beat_unit}, voices};
    for (int i = 0; i < COMPOSER_INTENSITY_WEIGHTS; i++) {
        measuring.weights[i] = request->preferences.intensity.weights[i];
    }
    bool ok = true;
    Rational from;
    Rational to;
    cJSON *intro = cJSON_GetObjectItemCaseSensitive(passes, "intro");
    cJSON *ending = cJSON_GetObjectItemCaseSensitive(passes, "ending");
    cJSON *rows = cJSON_GetObjectItemCaseSensitive(passes, "rows");
    Measure intro_measure = {false, {0, 1}};
    Measure ending_measure = {false, {0, 1}};
    if (span_of_role(&measuring, SECTION_ROLE_INTRO, &from, &to)) {
        intro_measure = measure_span(&measuring, from, to);
    }
    if (span_of_role(&measuring, SECTION_ROLE_ENDING, &from, &to)) {
        ending_measure = measure_span(&measuring, from, to);
    }
    ok = add_measure(intro, intro_measure) && add_measure(ending, ending_measure);
    /* The loop sections (body and turnaround) of the performance come in the passes' order, the same number of them in each. */
    size_t loop_sections[PIECE_PERFORMED_MAX];
    size_t loop_count = 0;
    for (size_t i = 0; i < measuring.played_count; i++) {
        if (played[i].role == SECTION_ROLE_BODY || played[i].role == SECTION_ROLE_TURNAROUND) {
            loop_sections[loop_count++] = i;
        }
    }
    int count = plan_passes_member->count;
    size_t per_pass = (size_t)count > 0 ? loop_count / (size_t)count : 0;
    Measure measures[PLAN_PASSES_MAX];
    memset(measures, 0, sizeof(measures));
    for (int pass = 0; ok && pass < count && per_pass > 0; pass++) {
        const Played *first = &played[loop_sections[(size_t)pass * per_pass]];
        const Played *last = &played[loop_sections[(size_t)pass * per_pass + per_pass - 1]];
        measures[pass] = measure_span(&measuring, first->span.start, last->end);
        cJSON *row = cJSON_GetArrayItem(rows, pass);
        cJSON *sections = cJSON_CreateArray();
        ok = row != NULL && sections != NULL && add_measure(row, measures[pass]) && cJSON_AddItemToObject(row, "sections", sections);
        if (!ok) {
            cJSON_Delete(sections);
            break;
        }
        for (size_t s = 0; ok && s < per_pass; s++) {
            const Played *section = &played[loop_sections[(size_t)pass * per_pass + s]];
            const char *id = plan_node_name(loop, section->source);
            cJSON *entry = cJSON_CreateObject();
            ok = entry != NULL && cJSON_AddStringToObject(entry, "id", id ? id : "") && add_measure(entry, measure_span(&measuring, section->span.start, section->end)) &&
                 cJSON_AddItemToArray(sections, entry);
            if (!ok) {
                cJSON_Delete(entry);
            }
        }
    }
    const char *energy = request->passes.energy[0] ? request->passes.energy : "rise";
    ok = ok && cJSON_AddStringToObject(passes, "energy", energy) &&
         cJSON_AddBoolToObject(passes, "holds", follows(energy, request->passes.peak, measures, count));
    piece_performance_destroy(&performance);
    return ok;
}
