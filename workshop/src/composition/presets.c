#include "composition/presets.h"

#include <stdio.h>
#include <string.h>

#include <ursatz_composer/composer_api.h>

#include "base/knowledge.h"

#include "composition/composer_client.h"

static bool refuse(char *path, size_t path_size, char *message, size_t message_size, const char *where, const char *text) {
    snprintf(path, path_size, "%s", where);
    snprintf(message, message_size, "%s", text);
    return false;
}

bool workshop_preset_entry_check(const cJSON *entry, char *path, size_t path_size, char *message, size_t message_size) {
    const cJSON *kind = cJSON_GetObjectItemCaseSensitive(entry, "kind");
    if (!cJSON_IsString(kind) || strcmp(kind->valuestring, "preset") != 0) {
        return true;
    }
    const cJSON *subtype = cJSON_GetObjectItemCaseSensitive(entry, "subtype");
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(entry, "content");
    if (!cJSON_IsString(subtype) || strcmp(subtype->valuestring, "transformation") != 0) {
        return refuse(path, path_size, message, message_size, "/subtype", "a preset's subtype is transformation");
    }
    if (!cJSON_IsObject(content)) {
        return refuse(path, path_size, message, message_size, "/content", "a transformation preset's content is an object");
    }
    char *text = cJSON_PrintUnformatted(content);
    if (!text) {
        return refuse(path, path_size, message, message_size, "", "out of memory");
    }
    ComposerResponse response;
    memset(&response, 0, sizeof response);
    UrsatzStatus status = composer_api_validate(workshop_composer_context_global(), "preset", text, &response);
    cJSON_free(text);
    if (status != URSATZ_OK) {
        /* The Composer's path is the content's own: it goes under /content. */
        snprintf(path, path_size, "/content%s", response.error.path);
        snprintf(message, message_size, "%s", response.error.message[0] ? response.error.message : "the Composer refused the preset");
    }
    composer_response_destroy(&response);
    return status == URSATZ_OK;
}
