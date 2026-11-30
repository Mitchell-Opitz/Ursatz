#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/motive.h>
#include <ursatz_composer/motive_analysis.h>

#include "api_internal.h"
#include "util/job.h"

/* combine (docs/combine.md): a join of 2 to 4 motives' segments, K10's first multi-source operation (R-808). */

typedef struct {
    Motive motive;
    bool has_label;
    char label[MOTIVE_SKETCH_LABEL_SIZE];
} CombinePart;

static bool whole_member(const cJSON *item, long *out) {
    if (!cJSON_IsNumber(item) || item->valuedouble != (double)(long)item->valuedouble) {
        return false;
    }
    *out = (long)item->valuedouble;
    return true;
}

/* A copy of the part that is read in the request's meter and key with the melodic role; segment and transpose are not its own. */
static cJSON *part_motive_request(const cJSON *part, const cJSON *request) {
    cJSON *copy = cJSON_Duplicate(part, true);
    if (!copy) {
        return NULL;
    }
    cJSON_DeleteItemFromObjectCaseSensitive(copy, "segment");
    cJSON_DeleteItemFromObjectCaseSensitive(copy, "transpose");
    const cJSON *key = cJSON_GetObjectItemCaseSensitive(request, "key");
    cJSON *meter_copy = cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(request, "meter"), true);
    cJSON *key_copy = key && !cJSON_IsNull(key) ? cJSON_Duplicate(key, true) : cJSON_CreateString("C major");
    cJSON *role = cJSON_CreateString("melodic");
    if (!meter_copy || !key_copy || !role || !cJSON_AddItemToObject(copy, "meter", meter_copy)) {
        cJSON_Delete(meter_copy);
        cJSON_Delete(key_copy);
        cJSON_Delete(role);
        cJSON_Delete(copy);
        return NULL;
    }
    if (!cJSON_AddItemToObject(copy, "key", key_copy)) {
        cJSON_Delete(key_copy);
        cJSON_Delete(role);
        cJSON_Delete(copy);
        return NULL;
    }
    if (!cJSON_AddItemToObject(copy, "role", role)) {
        cJSON_Delete(role);
        cJSON_Delete(copy);
        return NULL;
    }
    return copy;
}

static void labels_text(const MotiveAnalysis *analysis, char *out, size_t size) {
    out[0] = '\0';
    for (size_t i = 0; i < analysis->segment_count; i++) {
        size_t used = strlen(out);
        snprintf(out + used, size - used, "%s%s", i ? ", " : "", analysis->segments[i].label);
    }
}

/* The segment of a part: a label of its analysis, {"first", "last"}, or none. */
static UrsatzStatus read_segment(const cJSON *part, const Motive *motive, const char *base, MotiveJoinPart *join,
                                   CombinePart *info, UrsatzError *error) {
    const cJSON *segment = cJSON_GetObjectItemCaseSensitive(part, "segment");
    char path[96];
    snprintf(path, sizeof path, "%s/segment", base);
    if (!segment || cJSON_IsNull(segment)) {
        return URSATZ_OK;
    }
    if (cJSON_IsString(segment)) {
        MotiveAnalysis analysis;
        if (!motive_analyze(motive, &analysis)) {
            return api_fail(error, URSATZ_ERR_INTERNAL, path, "cannot analyze the motive for its segments");
        }
        for (size_t i = 0; i < analysis.segment_count; i++) {
            if (strcmp(analysis.segments[i].label, segment->valuestring) == 0) {
                join->has_segment = true;
                join->segment = analysis.segments[i];
                info->has_label = true;
                snprintf(info->label, sizeof info->label, "%s", analysis.segments[i].label);
                return URSATZ_OK;
            }
        }
        char labels[128];
        labels_text(&analysis, labels, sizeof labels);
        return api_fail(error, URSATZ_ERR_REQUEST, path, "no segment '%s': the motive's segments are %s", segment->valuestring,
                        labels);
    }
    long first;
    long last;
    if (!cJSON_IsObject(segment) || !whole_member(cJSON_GetObjectItemCaseSensitive(segment, "first"), &first) ||
        !whole_member(cJSON_GetObjectItemCaseSensitive(segment, "last"), &last) || first < 0 || last < 0) {
        return api_fail(error, URSATZ_ERR_REQUEST, path,
                        "segment must be a label or {\"first\", \"last\"}, the 0-based indices of its first and last note");
    }
    join->has_segment = true;
    memset(&join->segment, 0, sizeof join->segment);
    join->segment.first = (size_t)first;
    join->segment.last = (size_t)last;
    return URSATZ_OK;
}

static UrsatzStatus read_part(const cJSON *request, const KnowledgeSnapshot *knowledge, size_t index, CombinePart *info,
                                MotiveJoinPart *join, UrsatzError *error) {
    const cJSON *part = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(request, "parts"), (int)index);
    char base[48];
    snprintf(base, sizeof base, "/parts/%zu", index);
    if (!cJSON_IsObject(part)) {
        return api_fail(error, URSATZ_ERR_REQUEST, base, "a part must be a motive request with an input");
    }
    static const char *const OWN[] = {"meter", "key", "role"};
    for (size_t i = 0; i < sizeof OWN / sizeof OWN[0]; i++) {
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(part, OWN[i]);
        if (item && !cJSON_IsNull(item)) {
            char path[64];
            snprintf(path, sizeof path, "%s/%s", base, OWN[i]);
            return api_fail(error, URSATZ_ERR_REQUEST, path, "a part is read in the request's meter and key");
        }
    }
    memset(join, 0, sizeof *join);
    join->motive = &info->motive;
    const cJSON *transpose = cJSON_GetObjectItemCaseSensitive(part, "transpose");
    if (transpose && !cJSON_IsNull(transpose)) {
        long by;
        if (!whole_member(transpose, &by)) {
            char path[64];
            snprintf(path, sizeof path, "%s/transpose", base);
            return api_fail(error, URSATZ_ERR_REQUEST, path, "transpose must be a whole number from -7 to 7");
        }
        join->transpose = by < -1000 ? -1000 : by > 1000 ? 1000 : (int)by;
    }
    cJSON *copy = part_motive_request(part, request);
    if (!copy) {
        return api_fail_alloc(error);
    }
    UrsatzStatus status = api_read_motive(copy, base, knowledge, &info->motive, NULL, error);
    cJSON_Delete(copy);
    if (status != URSATZ_OK) {
        return status;
    }
    return read_segment(part, &info->motive, base, join, info, error);
}

static UrsatzStatus refuse_join(MotiveJoinResult result, size_t failed, size_t note_count, UrsatzError *error) {
    char path[64];
    snprintf(path, sizeof path, "/parts/%zu", failed);
    switch (result) {
    case MOTIVE_JOIN_ERR_FORM:
        return api_fail(error, URSATZ_ERR_REQUEST, path, "part %zu must be a full melodic motive: a rhythm or a contour has no notes to join",
                        failed + 1);
    case MOTIVE_JOIN_ERR_KEY:
        return api_fail(error, URSATZ_ERR_REQUEST, path, "part %zu is in another key than part 1", failed + 1);
    case MOTIVE_JOIN_ERR_TIME:
        return api_fail(error, URSATZ_ERR_REQUEST, path, "part %zu is in another meter than part 1", failed + 1);
    case MOTIVE_JOIN_ERR_SEGMENT:
        snprintf(path, sizeof path, "/parts/%zu/segment", failed);
        return api_fail(error, URSATZ_ERR_REQUEST, path, "part %zu has no such segment: a segment is 2 or more notes of its motive", failed + 1);
    case MOTIVE_JOIN_ERR_TRANSPOSE:
        snprintf(path, sizeof path, "/parts/%zu/transpose", failed);
        return api_fail(error, URSATZ_ERR_REQUEST, path, "transpose must be from -7 to 7 steps of the key's scale");
    case MOTIVE_JOIN_ERR_NOTES:
        return api_fail(error, URSATZ_ERR_REQUEST, "/parts", "the joined motive has %zu notes; a motive holds %d", note_count,
                        MOTIVE_MAX_NOTES);
    case MOTIVE_JOIN_ERR_CHORDS:
        return api_fail(error, URSATZ_ERR_REQUEST, "/parts", "the joined motive has more than %d chords; a motive holds %d",
                        MOTIVE_MAX_CHORDS, MOTIVE_MAX_CHORDS);
    case MOTIVE_JOIN_ERR_PARTS:
    default:
        return api_fail(error, URSATZ_ERR_REQUEST, "/parts", "a join takes 2 to %d parts", MOTIVE_JOIN_PARTS_MAX);
    }
}

/* A start in beats of the meter as text: "0", "5/2". */
static void beats_text(Rational onset, Rational beat, char *out, size_t size) {
    Rational beats;
    if (rational_div(onset, beat, &beats) != RATIONAL_OK) {
        snprintf(out, size, "0");
    } else if (beats.den == 1) {
        snprintf(out, size, "%lld", (long long)beats.num);
    } else {
        snprintf(out, size, "%lld/%lld", (long long)beats.num, (long long)beats.den);
    }
}

static cJSON *combine_document(const Motive *joined, const MotiveJoinPart *join, const CombinePart *info, size_t count) {
    cJSON *document = cJSON_CreateObject();
    cJSON *motive = api_motive_document(joined);
    MotiveAnalysis analysis;
    if (!document || !motive || !motive_analyze(joined, &analysis) || !api_add(document, "motive", motive)) {
        cJSON_Delete(document);
        return NULL;
    }
    cJSON *parts = cJSON_AddArrayToObject(document, "parts");
    char derivation[512] = "";
    for (size_t k = 0; parts && k < count; k++) {
        const MotiveSketchFeature *feature = &joined->features[k];
        cJSON *row = cJSON_CreateObject();
        if (!row) {
            cJSON_Delete(document);
            return NULL;
        }
        char start[48];
        beats_text(joined->notes[feature->first].onset, analysis.beat_length, start, sizeof start);
        size_t source_first = join[k].has_segment ? join[k].segment.first : 0;
        size_t source_last = join[k].has_segment ? join[k].segment.last : info[k].motive.note_count - 1;
        if (info[k].has_label) {
            cJSON_AddStringToObject(row, "segment", info[k].label);
        } else {
            cJSON_AddNullToObject(row, "segment");
        }
        cJSON_AddNumberToObject(row, "first", (double)source_first);
        cJSON_AddNumberToObject(row, "last", (double)source_last);
        cJSON_AddNumberToObject(row, "transpose", join[k].transpose);
        cJSON_AddStringToObject(row, "start", start);
        cJSON_AddNumberToObject(row, "notes", (double)(feature->last - feature->first + 1));
        cJSON_AddItemToArray(parts, row);
        char piece[96];
        if (info[k].has_label) {
            snprintf(piece, sizeof piece, "%s of part %zu", info[k].label, k + 1);
        } else if (join[k].has_segment) {
            snprintf(piece, sizeof piece, "notes %zu to %zu of part %zu", source_first, source_last, k + 1);
        } else {
            snprintf(piece, sizeof piece, "all of part %zu", k + 1);
        }
        size_t used = strlen(derivation);
        snprintf(derivation + used, sizeof derivation - used, "%s%s", k ? " then " : "", piece);
    }
    if (!parts || !cJSON_AddStringToObject(document, "derivation", derivation)) {
        cJSON_Delete(document);
        return NULL;
    }
    return document;
}

static UrsatzStatus combine_request(const cJSON *request, const KnowledgeSnapshot *knowledge, const UrsatzJob *job,
                                      ComposerResponse *out) {
    UrsatzError *error = &out->error;
    if (job_step(job, "combine", 0, 1)) {
        return api_fail(error, URSATZ_ERR_CANCELLED, "", "cancelled");
    }
    const cJSON *meter = cJSON_GetObjectItemCaseSensitive(request, "meter");
    if (!meter || cJSON_IsNull(meter)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/meter", "meter is required: every part is read in it");
    }
    bool detail = false;
    if (!api_member_bool(request, "detail", &detail, NULL, error)) {
        return URSATZ_ERR_REQUEST;
    }
    const cJSON *parts = cJSON_GetObjectItemCaseSensitive(request, "parts");
    int count = cJSON_IsArray(parts) ? cJSON_GetArraySize(parts) : 0;
    if (count < 2 || count > MOTIVE_JOIN_PARTS_MAX) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/parts", "a join takes 2 to %d parts", MOTIVE_JOIN_PARTS_MAX);
    }
    CombinePart *info = calloc((size_t)count, sizeof *info);
    MotiveJoinPart join[MOTIVE_JOIN_PARTS_MAX];
    Motive *joined = calloc(1, sizeof *joined);
    if (!info || !joined) {
        free(info);
        free(joined);
        return api_fail_alloc(error);
    }
    UrsatzStatus status = URSATZ_OK;
    for (size_t k = 0; status == URSATZ_OK && k < (size_t)count; k++) {
        status = read_part(request, knowledge, k, &info[k], &join[k], error);
    }
    if (status == URSATZ_OK) {
        size_t failed = 0;
        MotiveJoinResult result = motive_join(join, (size_t)count, joined, &failed);
        if (result != MOTIVE_JOIN_OK) {
            size_t notes = 0;
            for (size_t k = 0; k < (size_t)count; k++) {
                notes += join[k].has_segment ? join[k].segment.last - join[k].segment.first + 1 : info[k].motive.note_count;
            }
            status = refuse_join(result, failed, notes, error);
        }
    }
    if (status == URSATZ_OK) {
        cJSON *document = combine_document(joined, join, info, (size_t)count);
        status = document ? api_respond_json(out, document) : api_fail_alloc(error);
    }
    (void)detail;
    free(info);
    free(joined);
    return status;
}

UrsatzStatus composer_api_combine(const ComposerContext *context, const char *request_json, const UrsatzJob *job,
                                    ComposerResponse *out) {
    memset(out, 0, sizeof *out);
    CommonPracticeMaterials materials;
    UrsatzStatus status = api_require_knowledge(context, &materials, &out->error);
    if (status != URSATZ_OK) {
        return status;
    }
    cJSON *request = NULL;
    status = api_parse_request(request_json, &request, &out->error);
    if (status != URSATZ_OK) {
        return status;
    }
    status = combine_request(request, context->knowledge, job, out);
    cJSON_Delete(request);
    if (status != URSATZ_OK) {
        UrsatzError error = out->error;
        composer_response_destroy(out);
        out->error = error;
    }
    return status;
}
