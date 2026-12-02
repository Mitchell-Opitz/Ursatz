#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ursatz_composer/composer.h>
#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/export.h>
#include <plan/plan_json.h>
#include <ursatz_composer/render.h>
#include <realization/movement.h>
#include <realization/realization_json.h>
#include <realization/work.h>

#include "api_internal.h"
#include "api_passes.h"
#include "render/movement_build.h"
#include "structure/request_parse.h"
#include "structure/plan_util.h"
#include <ursatz_composer/piece_plan_keys.h>

static const char *skip_reason_text(RenderSkipReason reason) {
    return reason == RENDER_SKIP_NOT_REALIZED ? "not Given or Realized"
           : reason == RENDER_SKIP_MATERIAL   ? "source material"
           : reason == RENDER_SKIP_LAYER      ? "not in the layer"
           : reason == RENDER_SKIP_SEAM       ? "seam"
                                              : "lane is not rendered yet";
}

/* "loop": {"start": "2/1", "end": "14/1"} (whole notes from the start of the plan): the loopStart and loopEnd markers. */
static UrsatzStatus read_loop(const cJSON *request, PlanExportOptions *options, UrsatzError *error) {
    const cJSON *loop = cJSON_GetObjectItemCaseSensitive(request, "loop");
    if (!loop || cJSON_IsNull(loop)) {
        return URSATZ_OK;
    }
    if (!cJSON_IsObject(loop)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/loop", "loop must be {\"start\": \"2/1\", \"end\": \"14/1\"}");
    }
    static const char *const NAMES[2] = {"start", "end"};
    Rational values[2];
    for (int i = 0; i < 2; i++) {
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(loop, NAMES[i]);
        char path[24];
        snprintf(path, sizeof path, "/loop/%s", NAMES[i]);
        if (!cJSON_IsString(item) || !request_parse_ratio(item->valuestring, &values[i])) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "loop %s must be a time in whole notes, like \"2/1\" or \"3/2\"",
                            NAMES[i]);
        }
    }
    if (values[1].num * values[0].den <= values[0].num * values[1].den) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/loop", "loop end must come after loop start");
    }
    options->loop_markers = true;
    options->loop_start = (Rational){(long long)values[0].num, (long long)values[0].den};
    options->loop_end = (Rational){(long long)values[1].num, (long long)values[1].den};
    return URSATZ_OK;
}

/* The members that arrange an export (R-819): "arrangement" read into *scoring, "part" (the one part to write) copied into part, "parts" and
   "realization" (true: list the parts, return the realization). */
static UrsatzStatus read_arranging(const cJSON *request, const KnowledgeSnapshot *knowledge, PlanScoring *scoring, bool *has_scoring,
                                   char *part, size_t part_size, bool *want_parts, bool *want_realization, UrsatzError *error) {
    bool present = false;
    const char *text = NULL;
    part[0] = '\0';
    UrsatzStatus status = api_read_arrangement(request, knowledge, scoring, has_scoring, error);
    if (status != URSATZ_OK) {
        return status;
    }
    if (!api_member_string(request, "part", &text, &present, error)) {
        return URSATZ_ERR_REQUEST;
    }
    if (present) {
        if (text[0] == '\0' || strlen(text) >= part_size) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/part", "part must be the id of a part, under %zu characters", part_size);
        }
        snprintf(part, part_size, "%s", text);
    }
    if (!api_member_bool(request, "parts", want_parts, &present, error) ||
        !api_member_bool(request, "realization", want_realization, &present, error)) {
        return URSATZ_ERR_REQUEST;
    }
    return URSATZ_OK;
}

/* The parts of the work an export writes, as "parts": [{id, name, instrument, program, percussion}]. */
static cJSON *parts_json(const Movement *movement) {
    cJSON *array = cJSON_CreateArray();
    for (size_t i = 0; array && i < movement_part_count(movement); i++) {
        const PerformerPart *part = movement_part_at(movement, i);
        cJSON *item = cJSON_CreateObject();
        if (!item || !cJSON_AddStringToObject(item, "id", performer_part_id(part)) || !cJSON_AddStringToObject(item, "name", performer_part_name(part)) ||
            !cJSON_AddStringToObject(item, "instrument", performer_part_instrument(part)) ||
            !cJSON_AddNumberToObject(item, "program", performer_part_midi_program(part)) ||
            !cJSON_AddBoolToObject(item, "percussion", performer_part_percussion(part)) || !cJSON_AddItemToArray(array, item)) {
            cJSON_Delete(item);
            cJSON_Delete(array);
            return NULL;
        }
    }
    return array;
}

/* The playability of `plan` as the member of a one-member document *check (R-833), or NULL; the caller deletes it. */
static UrsatzStatus check_playability(const Plan *plan, const KnowledgeSnapshot *knowledge, cJSON **check, UrsatzError *error) {
    *check = cJSON_CreateObject();
    if (*check == NULL) {
        return api_fail_alloc(error);
    }
    UrsatzStatus status = api_add_playability(*check, plan, knowledge, error);
    if (status != URSATZ_OK) {
        cJSON_Delete(*check);
        *check = NULL;
    }
    return status;
}

/* Moves the "playability" member of `check` (when there is one) to `response`; false when memory runs out. */
static bool move_playability(cJSON *response, cJSON *check) {
    if (check == NULL) {
        return true;
    }
    cJSON *member = cJSON_DetachItemFromObjectCaseSensitive(check, "playability");
    cJSON_Delete(check);
    return member != NULL && api_add(response, "playability", member);
}

/*
 * What "part", "parts" and "realization" ask of the work the plan makes (R-819): the work is built whole, so a "part" is checked against
 * the parts the arrangement makes ("/part" "no part '<x>'"), "parts" gives their list and "realization" the realization document.
 */
static UrsatzStatus describe_work(const KnowledgeSnapshot *knowledge, const RenderedPlan *rendered, const PlanExportOptions *options,
                                  const char *only_part, bool want_parts, bool want_realization, cJSON **parts, cJSON **realization,
                                  UrsatzError *error) {
    *parts = NULL;
    *realization = NULL;
    PlanExportOptions whole = *options;
    whole.only_part = NULL;
    Work *work = NULL;
    PlanExportError detail;
    PlanExportResult built = rendered_plan_work(rendered, &whole, knowledge, &work, &detail);
    if (built != PLAN_EXPORT_OK) {
        return api_export_failure(error, built, "/plan", "cannot arrange the plan", &detail);
    }
    const Movement *movement = work_movement_at(work, 0);
    UrsatzStatus status = URSATZ_OK;
    if (only_part[0] != '\0' && movement_part_named((Movement *)movement, only_part) == NULL) {
        status = api_fail(error, URSATZ_ERR_REQUEST, "/part", "no part '%s'", only_part);
    }
    if (status == URSATZ_OK && want_parts) {
        *parts = parts_json(movement);
        status = *parts ? URSATZ_OK : api_fail_alloc(error);
    }
    if (status == URSATZ_OK && want_realization) {
        RealizationJsonError realization_error;
        char *text = realization_work_to_json(work, &realization_error);
        *realization = text ? cJSON_Parse(text) : NULL;
        free(text);
        status = *realization ? URSATZ_OK : api_fail_alloc(error);
    }
    work_destroy(work);
    if (status != URSATZ_OK) {
        cJSON_Delete(*parts);
        cJSON_Delete(*realization);
        *parts = *realization = NULL;
    }
    return status;
}

UrsatzStatus composer_api_export(const ComposerContext *context, const char *request_json,
                                   const UrsatzJob *job, ComposerResponse *out) {
    memset(out, 0, sizeof *out);
    UrsatzStatus context_status = api_require_knowledge(context, NULL, &out->error);
    if (context_status != URSATZ_OK) {
        return context_status;
    }
    cJSON *request = NULL;
    UrsatzStatus status = api_parse_request(request_json, &request, &out->error);
    if (status != URSATZ_OK) {
        return status;
    }
    if (job_step(job, "export", 0, 1)) {
        cJSON_Delete(request);
        return api_fail(&out->error, URSATZ_ERR_CANCELLED, "", "cancelled");
    }

    const cJSON *plan_member = cJSON_GetObjectItemCaseSensitive(request, "plan");
    const cJSON *midi_member = cJSON_GetObjectItemCaseSensitive(request, "midi");
    const cJSON *musicxml_member = cJSON_GetObjectItemCaseSensitive(request, "musicxml");
    const cJSON *plain_member = cJSON_GetObjectItemCaseSensitive(request, "plain_midi");
    const cJSON *file_member = cJSON_GetObjectItemCaseSensitive(request, "plan_file");
    PlanExportOptions options = plan_export_options_default();
    if (!cJSON_IsObject(plan_member)) {
        status = api_fail(&out->error, URSATZ_ERR_REQUEST, "/plan", "plan must be a plan object");
    } else if ((midi_member && !cJSON_IsBool(midi_member)) || (musicxml_member && !cJSON_IsBool(musicxml_member)) ||
               (plain_member && !cJSON_IsBool(plain_member)) || (file_member && !cJSON_IsBool(file_member))) {
        const char *path = midi_member && !cJSON_IsBool(midi_member)       ? "/midi"
                           : musicxml_member && !cJSON_IsBool(musicxml_member) ? "/musicxml"
                           : plain_member && !cJSON_IsBool(plain_member)       ? "/plain_midi"
                                                                               : "/plan_file";
        status = api_fail(&out->error, URSATZ_ERR_REQUEST, path, "%s must be true or false", path + 1);
    } else {
        status = api_read_tempo(request, &options, &out->error);
    }
    if (status != URSATZ_OK) {
        cJSON_Delete(request);
        return status;
    }
    if (cJSON_IsTrue(plain_member)) {
        options.track_names = false;
        options.section_markers = false;
    }
    status = read_loop(request, &options, &out->error);
    if (status != URSATZ_OK) {
        cJSON_Delete(request);
        return status;
    }
    PlanScoring scoring;
    bool has_scoring = false;
    char only_part[64];
    bool want_parts = false;
    bool want_realization = false;
    status = read_arranging(request, context->knowledge, &scoring, &has_scoring, only_part, sizeof(only_part), &want_parts,
                            &want_realization, &out->error);
    if (status != URSATZ_OK) {
        cJSON_Delete(request);
        return status;
    }
    PlanKeyboard keyboard;
    bool has_keyboard = false;
    status = api_read_keyboard(request, &keyboard, &has_keyboard, &out->error);
    if (status != URSATZ_OK) {
        cJSON_Delete(request);
        return status;
    }
    bool want_midi = cJSON_IsTrue(midi_member);
    bool want_musicxml = cJSON_IsTrue(musicxml_member);
    bool want_plan_file = cJSON_IsTrue(file_member);

    char *plan_text = cJSON_PrintUnformatted(plan_member);
    cJSON_Delete(request);
    if (!plan_text) {
        return api_fail(&out->error, URSATZ_ERR_ALLOC, "", "out of memory");
    }
    Plan *plan = NULL;
    PlanJsonError load_error;
    PlanResult loaded = plan_from_json_resolved(context->knowledge, plan_text, composer_plan_read_hooks(), &plan, &load_error);
    free(plan_text);
    if (loaded != PLAN_OK) {
        if (loaded == PLAN_ERR_ALLOC) {
            return api_fail(&out->error, URSATZ_ERR_ALLOC, "", "out of memory");
        }
        /* "form.children[1].span" is "/plan/form/children/1/span". */
        char pointer[sizeof out->error.path];
        size_t length = (size_t)snprintf(pointer, sizeof pointer, "/plan%s", load_error.path[0] ? "/" : "");
        for (const char *c = load_error.path; *c && length + 1 < sizeof pointer; c++) {
            if (*c == ']') {
                continue;
            }
            pointer[length++] = *c == '.' || *c == '[' ? '/' : *c;
        }
        pointer[length] = '\0';
        return api_fail(&out->error, URSATZ_ERR_REQUEST, pointer, "cannot read plan: %s%s%s", load_error.message,
                        load_error.path[0] ? " at " : "", load_error.path);
    }

    if (has_scoring && plan_set_scoring(plan, &scoring) != PLAN_OK) {
        plan_destroy(plan);
        return api_fail_alloc(&out->error);
    }
    if (has_keyboard && plan_set_keyboard(plan, &keyboard) != PLAN_OK) {
        plan_destroy(plan);
        return api_fail_alloc(&out->error);
    }
    cJSON *check = NULL;
    if (has_keyboard) {
        status = check_playability(plan, context->knowledge, &check, &out->error);
        if (status != URSATZ_OK) {
            plan_destroy(plan);
            return status;
        }
    }
    if (want_plan_file) {
        /* The plan as the library writes a plan file (holding the arrangement when the request gave one); with nothing else asked for, nothing is rendered. */
        PlanJsonError write_error;
        PlanProducer producer = composer_plan_producer(context->knowledge);
        out->plan_json = plan_to_json(plan, &producer, &write_error);
        if (!out->plan_json) {
            plan_destroy(plan);
            cJSON_Delete(check);
            return api_fail(&out->error, URSATZ_ERR_INTERNAL, "/plan", "cannot write plan: %s", write_error.message);
        }
        if (!want_midi && !want_musicxml && !want_parts && !want_realization) {
            plan_destroy(plan);
            cJSON *only = cJSON_CreateObject();
            if (!only || !cJSON_AddArrayToObject(only, "skipped")) {
                cJSON_Delete(check);
                cJSON_Delete(only);
                composer_response_destroy(out);
                return api_fail(&out->error, URSATZ_ERR_ALLOC, "", "out of memory");
            }
            if (!move_playability(only, check)) {
                cJSON_Delete(only);
                composer_response_destroy(out);
                return api_fail(&out->error, URSATZ_ERR_ALLOC, "", "out of memory");
            }
            return api_respond_json(out, only);
        }
    }

    RenderedPlan rendered;
    PlanExportError detail;
    PlanExportResult result = api_piece_render_plan(plan, &rendered, &detail);
    plan_destroy(plan);
    if (result != PLAN_EXPORT_OK) {
        cJSON_Delete(check);
        return api_export_failure(&out->error, result, "/plan", "cannot render plan", NULL);
    }

    cJSON *parts = NULL;
    cJSON *realization = NULL;
    if (want_parts || want_realization || only_part[0] != '\0') {
        status = describe_work(context->knowledge, &rendered, &options, only_part, want_parts, want_realization, &parts, &realization, &out->error);
    }
    options.only_part = only_part[0] != '\0' ? only_part : NULL;
    if (status == URSATZ_OK && want_midi) {
        result = rendered_plan_midi_bytes(context->knowledge, &rendered, &options, &out->midi, &out->midi_size, &detail);
        if (result != PLAN_EXPORT_OK) {
            status = api_export_failure(&out->error, result, "/plan", "MIDI export failed", &detail);
        }
    }
    if (status == URSATZ_OK && want_musicxml) {
        result = rendered_plan_musicxml_text(context->knowledge, &rendered, &options, &out->musicxml, &detail);
        if (result != PLAN_EXPORT_OK) {
            status = api_export_failure(&out->error, result, "/plan", "MusicXML export failed", &detail);
        }
    }

    cJSON *response = status == URSATZ_OK ? cJSON_CreateObject() : NULL;
    cJSON *skipped = response ? cJSON_AddArrayToObject(response, "skipped") : NULL;
    if (skipped && parts) {
        skipped = cJSON_AddItemToObject(response, "parts", parts) ? skipped : NULL;
        parts = NULL;
    }
    if (skipped && realization) {
        skipped = cJSON_AddItemToObject(response, "realization", realization) ? skipped : NULL;
        realization = NULL;
    }
    cJSON_Delete(parts);
    cJSON_Delete(realization);
    if (skipped && !move_playability(response, check)) {
        skipped = NULL;
    } else if (!skipped) {
        cJSON_Delete(check);
    }
    for (size_t i = 0; skipped && i < rendered.skipped_count; i++) {
        const RenderSkip *skip = &rendered.skipped[i];
        cJSON *item = cJSON_CreateObject();
        if (!item || !cJSON_AddNumberToObject(item, "span", (double)skip->span) ||
            !cJSON_AddStringToObject(item, "lane", plan_lane_name(skip->lane)) ||
            !cJSON_AddStringToObject(item, "reason", skip_reason_text(skip->reason)) ||
            !cJSON_AddItemToArray(skipped, item)) {
            cJSON_Delete(item);
            skipped = NULL;
        }
    }
    rendered_plan_destroy(&rendered);
    if (status == URSATZ_OK && !skipped) {
        cJSON_Delete(response);
        status = api_fail(&out->error, URSATZ_ERR_ALLOC, "", "out of memory");
    } else if (status == URSATZ_OK) {
        status = api_respond_json(out, response);
    }
    if (status != URSATZ_OK) {
        UrsatzError error = out->error;
        composer_response_destroy(out);
        out->error = error;
    }
    return status;
}
