#include "preferences/preferences_internal.h"

#include <stdio.h>
#include <string.h>

/* The intensity group of the preferences document (P76 B7, R-846): weights, a whole number 0 to 20 for each of register, density, brightness, tension and dynamics. */

static const char *const NAMES[COMPOSER_INTENSITY_WEIGHTS] = {"register", "density", "brightness", "tension", "dynamics"};

const char *preferences_intensity_name(size_t index) {
    return index < COMPOSER_INTENSITY_WEIGHTS ? NAMES[index] : NULL;
}

static bool read_weights(const cJSON *object, IntensitySettings *intensity, const Refusal *refusal) {
    const cJSON *item;
    if (!cJSON_IsObject(object)) {
        return preferences_refuse_in(refusal, "intensity", "weights", "must be an object of whole numbers 0 to 20");
    }
    cJSON_ArrayForEach(item, object) {
        char key[COMPOSER_PREFERENCES_PATH_MAX];
        snprintf(key, sizeof(key), "weights/%s", item->string);
        size_t index = 0;
        while (index < COMPOSER_INTENSITY_WEIGHTS && strcmp(item->string, NAMES[index]) != 0) {
            index++;
        }
        if (index == COMPOSER_INTENSITY_WEIGHTS) {
            return preferences_refuse_in(refusal, "intensity", key, "unknown name: register, density, brightness, tension or dynamics");
        }
        unsigned weight = 0;
        if (!preferences_read_unsigned_in(item, "intensity", key, 0, WEIGHT_MAX, &weight, refusal)) {
            return false;
        }
        intensity->weights[index] = weight;
    }
    return true;
}

bool preferences_read_intensity(const cJSON *group, ComposerPreferences *preferences, const Refusal *refusal) {
    const cJSON *item;
    if (!cJSON_IsObject(group)) {
        return preferences_refuse(refusal, "intensity", "must be an object");
    }
    cJSON_ArrayForEach(item, group) {
        if (strcmp(item->string, "weights") == 0) {
            if (!read_weights(item, &preferences->intensity, refusal)) {
                return false;
            }
        } else {
            return preferences_refuse_in(refusal, "intensity", item->string, "unknown member");
        }
    }
    return true;
}

cJSON *preferences_write_intensity(const ComposerPreferences *preferences) {
    cJSON *group = cJSON_CreateObject();
    cJSON *weights = group ? cJSON_AddObjectToObject(group, "weights") : NULL;
    bool ok = weights != NULL;
    for (size_t i = 0; ok && i < COMPOSER_INTENSITY_WEIGHTS; i++) {
        ok = preferences_add_number(weights, NAMES[i], preferences->intensity.weights[i]);
    }
    if (!ok) {
        cJSON_Delete(group);
        return NULL;
    }
    return group;
}
