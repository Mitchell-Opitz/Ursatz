#include "listen_heard.h"

#include <stdlib.h>
#include <string.h>

#include <common/files.h>

#include "cli_options.h"

/* The variety a heard batch uses when the settings give none. */
#define LISTEN_HEARD_VARIETY 20

int listen_heard_read(const char *path, size_t limit, cJSON **out) {
    *out = cJSON_CreateArray();
    if (!*out) {
        return cli_fail(CLI_EXIT_UNSATISFIABLE, "out of memory");
    }
    if (!common_path_exists(path)) {
        return 0;
    }
    char *text = NULL;
    UrsatzError error;
    memset(&error, 0, sizeof error);
    if (common_file_read(path, &text, NULL, &error) != URSATZ_OK) {
        cJSON_Delete(*out);
        *out = NULL;
        return cli_fail(CLI_EXIT_USAGE, "cannot read heard file '%s'", path);
    }
    size_t number = 0;
    for (char *line = text; line && *line;) {
        char *end = strchr(line, '\n');
        if (end) {
            *end = '\0';
        }
        number++;
        const char *first = line;
        while (*first == ' ' || *first == '\t' || *first == '\r') {
            first++;
        }
        if (*first) {
            cJSON *motive = cJSON_Parse(first);
            if (!cJSON_IsObject(motive)) {
                cJSON_Delete(motive);
                cJSON_Delete(*out);
                *out = NULL;
                free(text);
                return cli_fail(CLI_EXIT_USAGE, "heard file '%s', line %zu, is not a motive document", path, number);
            }
            while (cJSON_GetArraySize(*out) >= (int)limit) {
                cJSON_DeleteItemFromArray(*out, 0);
            }
            if (!cJSON_AddItemToArray(*out, motive)) {
                cJSON_Delete(motive);
            }
        }
        line = end ? end + 1 : NULL;
    }
    free(text);
    return 0;
}

int listen_heard_append(const char *path, const cJSON *motives) {
    char *old = NULL;
    size_t size = 0;
    UrsatzError error;
    memset(&error, 0, sizeof error);
    if (common_path_exists(path) && common_file_read(path, &old, &size, &error) != URSATZ_OK) {
        return cli_fail(CLI_EXIT_WRITE, "cannot read heard file '%s'", path);
    }
    size_t total = size + 1;
    const cJSON *motive = NULL;
    char **lines = calloc((size_t)cJSON_GetArraySize(motives) + 1, sizeof(*lines));
    if (!lines) {
        free(old);
        return cli_fail(CLI_EXIT_UNSATISFIABLE, "out of memory");
    }
    size_t count = 0;
    cJSON_ArrayForEach(motive, motives) {
        lines[count] = cJSON_PrintUnformatted(motive);
        total += lines[count] ? strlen(lines[count]) + 1 : 0;
        count++;
    }
    char *whole = malloc(total + 1);
    int status = 0;
    if (!whole) {
        status = cli_fail(CLI_EXIT_UNSATISFIABLE, "out of memory");
    } else {
        size_t at = 0;
        if (old && size > 0) {
            memcpy(whole, old, size);
            at = size;
            if (whole[at - 1] != '\n') {
                whole[at++] = '\n';
            }
        }
        for (size_t i = 0; i < count; i++) {
            if (lines[i]) {
                size_t length = strlen(lines[i]);
                memcpy(whole + at, lines[i], length);
                at += length;
                whole[at++] = '\n';
            }
        }
        if (common_file_write_atomic(path, whole, at, &error) != URSATZ_OK) {
            status = cli_fail(CLI_EXIT_WRITE, "cannot write heard file '%s'", path);
        }
    }
    for (size_t i = 0; i < count; i++) {
        cJSON_free(lines[i]);
    }
    free(lines);
    free(whole);
    free(old);
    return status;
}

cJSON *listen_heard_settings(const cJSON *preferences) {
    cJSON *copy = preferences ? cJSON_Duplicate(preferences, true) : cJSON_CreateObject();
    if (!copy) {
        return NULL;
    }
    cJSON *candidates = cJSON_GetObjectItemCaseSensitive(copy, "candidates");
    if (!cJSON_IsObject(candidates)) {
        cJSON_DeleteItemFromObjectCaseSensitive(copy, "candidates");
        candidates = cJSON_AddObjectToObject(copy, "candidates");
    }
    const cJSON *variety = candidates ? cJSON_GetObjectItemCaseSensitive(candidates, "variety") : NULL;
    if (candidates && !(cJSON_IsNumber(variety) && variety->valuedouble > 0)) {
        cJSON_DeleteItemFromObjectCaseSensitive(candidates, "variety");
        if (!cJSON_AddNumberToObject(candidates, "variety", LISTEN_HEARD_VARIETY)) {
            candidates = NULL;
        }
    }
    if (!candidates) {
        cJSON_Delete(copy);
        return NULL;
    }
    return copy;
}
