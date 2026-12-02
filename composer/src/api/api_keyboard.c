#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <realization/movement.h>
#include <realization/performer_part.h>
#include <realization/playability.h>
#include <realization/work.h>
#include <theory/knowledge/instrument.h>
#include <theory/knowledge/rule_entry.h>
#include <ursatz_composer/critic.h>
#include <ursatz_composer/export.h>
#include <ursatz_composer/render.h>

#include <model/pitch/pitch_arithmetic.h>

#include "api/api_critique.h"
#include "api/api_internal.h"
#include "api/api_passes.h"
#include "render/movement_build.h"

/*
 * The request member `keyboard` (R-833) and the response member `playability`: how a piano part is written and what a person could not
 * play in it. See composer/docs/keyboard.md.
 */

UrsatzStatus api_read_keyboard(const cJSON *request, PlanKeyboard *out, bool *given, UrsatzError *error) {
    *given = false;
    memset(out, 0, sizeof(*out));
    const cJSON *keyboard = cJSON_GetObjectItemCaseSensitive(request, "keyboard");
    if (keyboard == NULL || cJSON_IsNull(keyboard)) {
        return URSATZ_OK;
    }
    if (!cJSON_IsObject(keyboard)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/keyboard", "keyboard is an object of hands and pedal");
    }
    for (const cJSON *member = keyboard->child; member != NULL; member = member->next) {
        if (strcmp(member->string, "hands") != 0 && strcmp(member->string, "pedal") != 0) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/keyboard", "keyboard takes hands and pedal, not '%s'", member->string);
        }
    }
    out->hands = PLAN_KEYBOARD_HANDS_FIT;
    out->pedal = PLAN_KEYBOARD_PEDAL_PATTERN;
    const cJSON *hands = cJSON_GetObjectItemCaseSensitive(keyboard, "hands");
    if (hands != NULL && !cJSON_IsNull(hands)) {
        if (cJSON_IsString(hands) && strcmp(hands->valuestring, "lines") == 0) {
            out->hands = PLAN_KEYBOARD_HANDS_LINES;
        } else if (cJSON_IsString(hands) && strcmp(hands->valuestring, "fit") == 0) {
            out->hands = PLAN_KEYBOARD_HANDS_FIT;
        } else {
            return api_fail(error, URSATZ_ERR_REQUEST, "/keyboard/hands", "hands is lines or fit");
        }
    }
    const cJSON *pedal = cJSON_GetObjectItemCaseSensitive(keyboard, "pedal");
    if (pedal != NULL && !cJSON_IsNull(pedal)) {
        if (cJSON_IsString(pedal) && strcmp(pedal->valuestring, "none") == 0) {
            out->pedal = PLAN_KEYBOARD_PEDAL_NONE;
        } else if (cJSON_IsString(pedal) && strcmp(pedal->valuestring, "chords") == 0) {
            out->pedal = PLAN_KEYBOARD_PEDAL_CHORDS;
        } else if (cJSON_IsString(pedal) && strcmp(pedal->valuestring, "pattern") == 0) {
            out->pedal = PLAN_KEYBOARD_PEDAL_PATTERN;
        } else {
            return api_fail(error, URSATZ_ERR_REQUEST, "/keyboard/pedal", "pedal is none, chords or pattern");
        }
    }
    *given = true;
    return URSATZ_OK;
}

/* The key signature in force at `at`: the last one at or before it, else the first; flats are preferred when it has any. */
static bool prefer_flats_at(const Movement *movement, MusicalTime at) {
    size_t count = movement_key_signature_count(movement);
    const MovementKeySignature *found = NULL;
    for (size_t i = 0; i < count; i++) {
        const MovementKeySignature *key = movement_key_signature_at(movement, i);
        if (found == NULL || rational_cmp(key->position.value, at.value) <= 0) {
            found = key;
        }
    }
    return found != NULL && found->sharps_flats < 0;
}

/* The name and octave of the part's note that sounds `midi` at `at`, as the note spells itself; else as the key signature spells it. */
static void heard_name(const Movement *movement, const PerformerPart *part, const PlayabilityFinding *finding, char out[32]) {
    out[0] = '\0';
    if (finding->midi <= 0) {
        return;
    }
    size_t notes = performer_part_note_count(part);
    for (size_t i = 0; i < notes; i++) {
        const PerformerNote *note = performer_part_note_at(part, i);
        if (note->midi == finding->midi && note->spelled && rational_equals(note->onset.value, finding->at.value)) {
            int octave = (note->midi - note->accidental) / 12 - 1;
            size_t at = 0;
            out[at++] = "ABCDEFG"[(int)note->letter];
            for (int a = 0; a < (note->accidental < 0 ? -note->accidental : note->accidental); a++) {
                out[at++] = note->accidental < 0 ? 'b' : '#';
            }
            snprintf(out + at, 32 - at, "%d", octave);
            return;
        }
    }
    pitch_name_of_midi(finding->midi, prefer_flats_at(movement, finding->at), out, 32);
}

static UrsatzStatus add_findings(cJSON *array, const Movement *movement, const PerformerPart *part, const Instrument *instrument,
                                 const KnowledgeSnapshot *knowledge, UrsatzError *error) {
    size_t count = 0;
    if (playability_check(movement, part, instrument, NULL, 0, &count) != REALIZATION_OK) {
        return api_fail(error, URSATZ_ERR_INTERNAL, "/keyboard", "cannot check the part '%s'", performer_part_id(part));
    }
    if (count == 0) {
        return URSATZ_OK;
    }
    PlayabilityFinding *found = (PlayabilityFinding *)calloc(count, sizeof(*found));
    if (found == NULL) {
        return api_fail_alloc(error);
    }
    UrsatzStatus status = URSATZ_OK;
    size_t kept = 0;
    if (playability_check(movement, part, instrument, found, count, &kept) != REALIZATION_OK || kept != count) {
        status = api_fail(error, URSATZ_ERR_INTERNAL, "/keyboard", "cannot check the part '%s'", performer_part_id(part));
    }
    for (size_t i = 0; status == URSATZ_OK && i < count; i++) {
        const PlayabilityFinding *finding = &found[i];
        const char *code = playability_rule_code(finding->rule);
        char id[64];
        size_t length = (size_t)snprintf(id, sizeof(id), "ursatz.rule.");
        for (const char *c = code; *c != '\0' && length + 1 < sizeof(id); c++) {
            id[length++] = *c == '_' ? '-' : *c;
        }
        id[length] = '\0';
        const RuleEntry *rule = knowledge_snapshot_rule(knowledge, id);
        CriticFinding critic;
        memset(&critic, 0, sizeof(critic));
        critic.bar = finding->bar;
        critic.beat = finding->beat;
        critic.count = finding->count;
        critic.value = rational_ratio(finding->value, 1);
        critic.limit = rational_ratio(finding->limit, 1);
        snprintf(critic.aspect, sizeof(critic.aspect), "%s", finding->staff == 2 ? "left" : "right");
        CriticFields fields;
        memset(&fields, 0, sizeof(fields));
        heard_name(movement, part, finding, fields.heard);
        char message[CRITIC_MESSAGE_MAX];
        critic_message(rule != NULL ? rule->message : code, &critic, &fields, message, sizeof(message));
        cJSON *item = cJSON_CreateObject();
        bool ok = item != NULL && cJSON_AddStringToObject(item, "part", performer_part_id(part)) &&
                  cJSON_AddStringToObject(item, "rule", code) && cJSON_AddNumberToObject(item, "bar", finding->bar) &&
                  api_add(item, "beat", api_critic_ratio_json(finding->beat)) && cJSON_AddNumberToObject(item, "staff", finding->staff) &&
                  cJSON_AddStringToObject(item, "message", message) && cJSON_AddItemToArray(array, item);
        if (!ok) {
            cJSON_Delete(item);
            status = api_fail_alloc(error);
        }
    }
    free(found);
    return status;
}

UrsatzStatus api_add_playability(cJSON *document, const Plan *plan, const KnowledgeSnapshot *knowledge, UrsatzError *error) {
    RenderedPlan rendered;
    PlanExportError detail;
    memset(&rendered, 0, sizeof(rendered));
    PlanExportResult rendered_ok = api_piece_render_plan(plan, &rendered, &detail);
    if (rendered_ok != PLAN_EXPORT_OK) {
        rendered_plan_destroy(&rendered);
        return api_export_failure(error, rendered_ok, "/keyboard", "cannot render the plan to check its playability", &detail);
    }
    PlanExportOptions options = plan_export_options_default();
    Work *work = NULL;
    PlanExportResult built = rendered_plan_work(&rendered, &options, knowledge, &work, &detail);
    if (built != PLAN_EXPORT_OK) {
        rendered_plan_destroy(&rendered);
        return api_export_failure(error, built, "/keyboard", "cannot arrange the plan to check its playability", &detail);
    }
    cJSON *array = cJSON_CreateArray();
    UrsatzStatus status = array != NULL ? URSATZ_OK : api_fail_alloc(error);
    const Movement *movement = work_movement_at(work, 0);
    size_t parts = movement != NULL ? movement_part_count(movement) : 0;
    for (size_t p = 0; status == URSATZ_OK && p < parts; p++) {
        const PerformerPart *part = movement_part_at(movement, p);
        const Instrument *instrument = knowledge_snapshot_instrument(knowledge, performer_part_instrument(part));
        if (instrument != NULL) {
            status = add_findings(array, movement, part, instrument, knowledge, error);
        }
    }
    if (status == URSATZ_OK && !api_add(document, "playability", array)) {
        status = api_fail_alloc(error);
        array = NULL;
    } else if (status == URSATZ_OK) {
        array = NULL;
    }
    cJSON_Delete(array);
    work_destroy(work);
    rendered_plan_destroy(&rendered);
    return status;
}
