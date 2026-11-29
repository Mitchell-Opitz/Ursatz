#include "preferences/preferences_internal.h"

#include <stdio.h>
#include <string.h>

#include <ursatz_composer/voicing.h>

/* The texture group of the preferences document (P73 B9, R-793): waive, a list of the voicing checks the stage does not hold, none twice. */

/* The words of the list, for the message of a refusal. */
static void words_text(char *out, size_t size) {
    size_t used = 0;
    out[0] = '\0';
    for (unsigned i = 0; i < VOICING_RULE_COUNT; i++) {
        int written = snprintf(out + used, size - used, "%s%s", i ? ", " : "", voicing_rule_name((VoicingRule)i));
        used += written > 0 && (size_t)written < size - used ? (size_t)written : 0;
    }
}

static bool read_waive(const cJSON *list, unsigned *bits, const Refusal *refusal) {
    unsigned found = 0;
    const cJSON *item;
    int index = 0;
    if (!cJSON_IsArray(list)) {
        return preferences_refuse_in(refusal, "texture", "waive", "must be a list of names");
    }
    cJSON_ArrayForEach(item, list) {
        VoicingRule rule = VOICING_RULE_PARALLEL_FIFTHS;
        char key[COMPOSER_PREFERENCES_PATH_MAX];
        snprintf(key, sizeof(key), "waive/%d", index++);
        if (!cJSON_IsString(item) || !voicing_rule_find(item->valuestring, &rule)) {
            char names[192];
            char message[COMPOSER_PREFERENCES_MESSAGE_MAX];
            words_text(names, sizeof(names));
            snprintf(message, sizeof(message), "is not a check the texture stage can waive: %s", names);
            return preferences_refuse_in(refusal, "texture", key, message);
        }
        if (found & (1u << rule)) {
            return preferences_refuse_in(refusal, "texture", key, "repeats a name of the list");
        }
        found |= 1u << rule;
    }
    *bits = found;
    return true;
}

bool preferences_read_texture(const cJSON *group, ComposerPreferences *preferences, const Refusal *refusal) {
    const cJSON *item;
    if (!cJSON_IsObject(group)) {
        return preferences_refuse(refusal, "texture", "must be an object");
    }
    cJSON_ArrayForEach(item, group) {
        if (strcmp(item->string, "waive") == 0) {
            if (!read_waive(item, &preferences->texture.waive, refusal)) {
                return false;
            }
        } else {
            return preferences_refuse_in(refusal, "texture", item->string, "unknown member");
        }
    }
    return true;
}

cJSON *preferences_write_texture(const ComposerPreferences *preferences) {
    cJSON *group = cJSON_CreateObject();
    cJSON *waive = group ? cJSON_AddArrayToObject(group, "waive") : NULL;
    bool ok = waive != NULL;
    for (unsigned i = 0; ok && i < VOICING_RULE_COUNT; i++) {
        if (preferences->texture.waive & (1u << i)) {
            cJSON *name = cJSON_CreateString(voicing_rule_name((VoicingRule)i));
            if (!name || !cJSON_AddItemToArray(waive, name)) {
                cJSON_Delete(name);
                ok = false;
            }
        }
    }
    if (!ok) {
        cJSON_Delete(group);
        return NULL;
    }
    return group;
}
