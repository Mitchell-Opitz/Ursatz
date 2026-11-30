#include "composition/forms.h"

#include <stdio.h>
#include <string.h>

#include <plan/section.h>
#include <plan/section_json.h>

#define FORM_SECTIONS_MAX 32

static bool refuse(char *path, size_t path_size, char *message, size_t message_size, const char *where, const char *text) {
    snprintf(path, path_size, "%s", where);
    snprintf(message, message_size, "%s", text);
    return false;
}

bool workshop_form_entry_check(const cJSON *entry, char *path, size_t path_size, char *message, size_t message_size) {
    const cJSON *kind = cJSON_GetObjectItemCaseSensitive(entry, "kind");
    if (!cJSON_IsString(kind) || strcmp(kind->valuestring, "form") != 0) {
        return true;
    }
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(entry, "content");
    const cJSON *meter = cJSON_GetObjectItemCaseSensitive(content, "meter");
    const cJSON *sections = cJSON_GetObjectItemCaseSensitive(content, "sections");
    static const char *const meters[] = {"2/4", "3/4", "4/4", "6/8"};
    bool meter_ok = false;
    for (size_t i = 0; cJSON_IsString(meter) && i < sizeof meters / sizeof meters[0]; i++) {
        meter_ok = meter_ok || strcmp(meter->valuestring, meters[i]) == 0;
    }
    if (!meter_ok) {
        return refuse(path, path_size, message, message_size, "/content/meter", "a form's meter is 2/4, 3/4, 4/4 or 6/8");
    }
    if (!cJSON_IsArray(sections) || cJSON_GetArraySize(sections) < 1 || cJSON_GetArraySize(sections) > FORM_SECTIONS_MAX) {
        return refuse(path, path_size, message, message_size, "/content/sections", "a form has 1 to 32 sections");
    }
    int index = 0;
    const cJSON *section;
    cJSON_ArrayForEach(section, sections) {
        char where[96];
        SectionDescription description;
        SectionError refused;
        snprintf(where, sizeof where, "/content/sections/%d", index);
        if (!cJSON_IsObject(section)) {
            return refuse(path, path_size, message, message_size, where, "a section is an object");
        }
        if (!section_from_json(section, SECTION_USE_REQUEST, NULL, 0, &description, &refused)) {
            snprintf(path, path_size, "%s%s", where, refused.path);
            snprintf(message, message_size, "%s", refused.message);
            return false;
        }
        int earlier = 0;
        const cJSON *other;
        cJSON_ArrayForEach(other, sections) {
            const cJSON *id = cJSON_GetObjectItemCaseSensitive(other, "id");
            const cJSON *mine = cJSON_GetObjectItemCaseSensitive(section, "id");
            if (earlier < index && cJSON_IsString(id) && cJSON_IsString(mine) && strcmp(id->valuestring, mine->valuestring) == 0) {
                snprintf(path, path_size, "%s/id", where);
                snprintf(message, message_size, "section id '%.15s' is used twice", mine->valuestring);
                return false;
            }
            earlier++;
        }
        index++;
    }
    return true;
}
