#include <stdio.h>
#include <string.h>

#include <theory/knowledge/knowledge_snapshot.h>
#include <ursatz_composer/lines.h>

#include "api_internal.h"

/*
 * The theme request member `lines` (R-818, docs/lines.md): the lines written beside the melody, bass and accompaniment of a composed theme.
 * `harmony` is null or {side, prefer, break}; `counter_melody`, `layers` and `drums` are the members of later branches of the phase.
 */

static bool refuse(UrsatzError *error, const char *path, const char *message) {
    api_fail(error, URSATZ_ERR_REQUEST, path, "%s", message);
    return false;
}

static bool read_harmony(const cJSON *item, LinesHarmony *out, UrsatzError *error) {
    memset(out, 0, sizeof(*out));
    out->side = LINES_BELOW;
    if (!cJSON_IsObject(item)) {
        return refuse(error, "/lines/harmony", "harmony is null or {\"side\", \"prefer\", \"break\"}");
    }
    for (const cJSON *member = item->child; member != NULL; member = member->next) {
        if (strcmp(member->string, "side") != 0 && strcmp(member->string, "prefer") != 0 && strcmp(member->string, "break") != 0) {
            char path[96];
            snprintf(path, sizeof(path), "/lines/harmony/%.60s", member->string);
            return refuse(error, path, "harmony takes side, prefer and break");
        }
    }
    const cJSON *side = cJSON_GetObjectItemCaseSensitive(item, "side");
    if (side != NULL && !cJSON_IsNull(side)) {
        if (cJSON_IsString(side) && strcmp(side->valuestring, "below") == 0) {
            out->side = LINES_BELOW;
        } else if (cJSON_IsString(side) && strcmp(side->valuestring, "above") == 0) {
            out->side = LINES_ABOVE;
        } else {
            return refuse(error, "/lines/harmony/side", "side is \"below\" or \"above\"");
        }
    }
    const cJSON *prefer = cJSON_GetObjectItemCaseSensitive(item, "prefer");
    if (prefer != NULL && !cJSON_IsNull(prefer)) {
        if (cJSON_IsString(prefer) && strcmp(prefer->valuestring, "thirds") == 0) {
            out->prefer_sixths = false;
        } else if (cJSON_IsString(prefer) && strcmp(prefer->valuestring, "sixths") == 0) {
            out->prefer_sixths = true;
        } else {
            return refuse(error, "/lines/harmony/prefer", "prefer is \"thirds\" or \"sixths\"");
        }
    }
    const cJSON *breaks = cJSON_GetObjectItemCaseSensitive(item, "break");
    if (breaks != NULL && !cJSON_IsNull(breaks)) {
        if (!cJSON_IsArray(breaks) || cJSON_GetArraySize(breaks) > LINES_BREAKS_MAX) {
            return refuse(error, "/lines/harmony/break", "break is a list of at most 32 of \"cadence\" and bar numbers from 1");
        }
        size_t index = 0;
        const cJSON *entry;
        cJSON_ArrayForEach(entry, breaks) {
            char path[96];
            snprintf(path, sizeof(path), "/lines/harmony/break/%zu", index++);
            if (cJSON_IsString(entry) && strcmp(entry->valuestring, "cadence") == 0) {
                out->break_cadence = true;
            } else if (cJSON_IsNumber(entry) && entry->valuedouble >= 1 && entry->valuedouble <= 100000 &&
                       entry->valuedouble == (double)(int)entry->valuedouble) {
                out->break_bars[out->break_count++] = (int)entry->valuedouble;
            } else {
                return refuse(error, path, "a break is \"cadence\" or a bar number from 1");
            }
        }
    }
    return true;
}

static bool read_counter(const cJSON *item, LinesRequest *out, UrsatzError *error) {
    out->counter_side = LINES_BELOW;
    if (!cJSON_IsObject(item)) {
        return refuse(error, "/lines/counter_melody", "counter_melody is null or {\"side\": \"below\" or \"above\"}");
    }
    for (const cJSON *member = item->child; member != NULL; member = member->next) {
        if (strcmp(member->string, "side") != 0) {
            char path[96];
            snprintf(path, sizeof(path), "/lines/counter_melody/%.60s", member->string);
            return refuse(error, path, "counter_melody takes side");
        }
    }
    const cJSON *side = cJSON_GetObjectItemCaseSensitive(item, "side");
    if (side != NULL && !cJSON_IsNull(side)) {
        if (cJSON_IsString(side) && strcmp(side->valuestring, "below") == 0) {
            out->counter_side = LINES_BELOW;
        } else if (cJSON_IsString(side) && strcmp(side->valuestring, "above") == 0) {
            out->counter_side = LINES_ABOVE;
        } else {
            return refuse(error, "/lines/counter_melody/side", "side is \"below\" or \"above\"");
        }
    }
    out->has_counter = true;
    return true;
}

static bool read_drums(const cJSON *item, const KnowledgeSnapshot *knowledge, const char *meter, LinesRequest *out, UrsatzError *error) {
    if (!cJSON_IsObject(item)) {
        return refuse(error, "/lines/drums", "drums is null or {\"groove\": the id of a K11 groove}");
    }
    for (const cJSON *member = item->child; member != NULL; member = member->next) {
        if (strcmp(member->string, "groove") != 0) {
            char path[96];
            snprintf(path, sizeof(path), "/lines/drums/%.60s", member->string);
            return refuse(error, path, "drums takes groove");
        }
    }
    const cJSON *groove = cJSON_GetObjectItemCaseSensitive(item, "groove");
    if (!cJSON_IsString(groove) || strlen(groove->valuestring) >= sizeof(out->groove)) {
        return refuse(error, "/lines/drums/groove", "groove is the id of a K11 groove");
    }
    const PatternEntry *entry = knowledge_snapshot_groove(knowledge, groove->valuestring);
    if (entry == NULL) {
        char message[160];
        snprintf(message, sizeof(message), "no groove '%.80s'", groove->valuestring);
        return refuse(error, "/lines/drums/groove", message);
    }
    char groove_meter[16];
    snprintf(groove_meter, sizeof(groove_meter), "%d/%d", entry->groove.beats_per_bar, entry->groove.beat_unit);
    if (meter != NULL && strcmp(meter, groove_meter) != 0) {
        char message[160];
        snprintf(message, sizeof(message), "the groove is %s; the theme is %.16s", groove_meter, meter);
        return refuse(error, "/lines/drums/groove", message);
    }
    snprintf(out->groove, sizeof(out->groove), "%s", groove->valuestring);
    out->has_drums = true;
    return true;
}

static bool read_layers(const cJSON *item, const KnowledgeSnapshot *knowledge, LinesRequest *out, UrsatzError *error) {
    if (!cJSON_IsArray(item) || cJSON_GetArraySize(item) < 1 || cJSON_GetArraySize(item) > LINES_LAYERS_MAX) {
        return refuse(error, "/lines/layers", "layers is 1 to 4 K11 accompaniment entry ids or {\"pattern\", \"layer\"}");
    }
    static const char *const NAMES[] = {"chords", "bass", "arpeggio", "pad"};
    const cJSON *entry;
    cJSON_ArrayForEach(entry, item) {
        char path[96];
        snprintf(path, sizeof(path), "/lines/layers/%zu", out->layer_count);
        const char *id = NULL;
        const cJSON *layer_member = NULL;
        if (cJSON_IsString(entry)) {
            id = entry->valuestring;
        } else if (cJSON_IsObject(entry)) {
            const cJSON *pattern = cJSON_GetObjectItemCaseSensitive(entry, "pattern");
            layer_member = cJSON_GetObjectItemCaseSensitive(entry, "layer");
            for (const cJSON *member = entry->child; member != NULL; member = member->next) {
                if (strcmp(member->string, "pattern") != 0 && strcmp(member->string, "layer") != 0) {
                    return refuse(error, path, "a layer takes pattern and layer");
                }
            }
            id = cJSON_IsString(pattern) ? pattern->valuestring : NULL;
        }
        if (id == NULL || strlen(id) >= sizeof(out->layers[0].id)) {
            return refuse(error, path, "a layer is the id of a K11 accompaniment entry or {\"pattern\", \"layer\"}");
        }
        const PatternEntry *found = knowledge_snapshot_pattern(knowledge, id);
        if (found == NULL || found->kind != PATTERN_KIND_ACCOMPANIMENT) {
            char message[160];
            snprintf(message, sizeof(message), "'%.80s' is not a K11 accompaniment entry", id);
            return refuse(error, path, message);
        }
        PatternLayer layer = found->accompaniment.layer;
        if (layer_member != NULL && !cJSON_IsNull(layer_member)) {
            bool known = false;
            for (int n = 0; cJSON_IsString(layer_member) && n < 4; n++) {
                if (strcmp(layer_member->valuestring, NAMES[n]) == 0) {
                    layer = (PatternLayer)n;
                    known = true;
                }
            }
            if (!known) {
                return refuse(error, path, "layer is \"chords\", \"bass\", \"arpeggio\" or \"pad\"");
            }
        }
        for (size_t l = 0; l < out->layer_count; l++) {
            if (out->layers[l].layer == layer) {
                return refuse(error, path, "two layers play the same layer; layers are distinct");
            }
        }
        snprintf(out->layers[out->layer_count].id, sizeof(out->layers[0].id), "%s", id);
        out->layers[out->layer_count++].layer = layer;
    }
    return true;
}

UrsatzStatus api_read_lines(const cJSON *request, const KnowledgeSnapshot *knowledge, const char *meter, LinesRequest *out, bool *given,
                            UrsatzError *error) {
    *given = false;
    memset(out, 0, sizeof(*out));
    const cJSON *lines = cJSON_GetObjectItemCaseSensitive(request, "lines");
    if (lines == NULL || cJSON_IsNull(lines)) {
        return URSATZ_OK;
    }
    if (!cJSON_IsObject(lines)) {
        return refuse(error, "/lines", "lines is an object with harmony, counter_melody, layers and drums") ? URSATZ_OK : URSATZ_ERR_REQUEST;
    }
    for (const cJSON *member = lines->child; member != NULL; member = member->next) {
        char path[96];
        snprintf(path, sizeof(path), "/lines/%.60s", member->string);
        if (strcmp(member->string, "harmony") == 0) {
            if (cJSON_IsNull(member)) {
                continue;
            }
            if (!read_harmony(member, &out->harmony, error)) {
                return URSATZ_ERR_REQUEST;
            }
            out->has_harmony = true;
        } else if (strcmp(member->string, "counter_melody") == 0) {
            if (!cJSON_IsNull(member) && !read_counter(member, out, error)) {
                return URSATZ_ERR_REQUEST;
            }
        } else if (strcmp(member->string, "layers") == 0) {
            if (!cJSON_IsNull(member) && !read_layers(member, knowledge, out, error)) {
                return URSATZ_ERR_REQUEST;
            }
        } else if (strcmp(member->string, "drums") == 0) {
            if (!cJSON_IsNull(member) && !read_drums(member, knowledge, meter, out, error)) {
                return URSATZ_ERR_REQUEST;
            }
        } else {
            refuse(error, path, "lines takes harmony, counter_melody, layers and drums");
            return URSATZ_ERR_REQUEST;
        }
    }
    *given = true;
    return URSATZ_OK;
}

/* One report of lines as the response writes it: {"harmony": {notes, thirds, sixths, held, chord, rests}} for each line that was asked for (a theme's entry, a piece's). NULL on failure. */
cJSON *api_lines_report_json(const LinesReport *report) {
    cJSON *item = cJSON_CreateObject();
    bool ok = item != NULL;
    if (ok && report->has_harmony) {
        const LinesHarmonyReport *h = &report->harmony;
        cJSON *harmony = cJSON_CreateObject();
        ok = harmony && cJSON_AddNumberToObject(harmony, "notes", (double)h->notes) && cJSON_AddNumberToObject(harmony, "thirds", (double)h->thirds) &&
             cJSON_AddNumberToObject(harmony, "sixths", (double)h->sixths) && cJSON_AddNumberToObject(harmony, "held", (double)h->held) &&
             cJSON_AddNumberToObject(harmony, "chord", (double)h->chord) && cJSON_AddNumberToObject(harmony, "rests", (double)h->rests) &&
             cJSON_AddItemToObject(item, "harmony", harmony);
        if (!ok) {
            cJSON_Delete(harmony);
        }
    }
    if (ok && report->has_counter) {
        const LinesCounterReport *c = &report->counter;
        cJSON *counter = cJSON_CreateObject();
        ok = counter && cJSON_AddNumberToObject(counter, "onsets", (double)c->onsets) && cJSON_AddNumberToObject(counter, "notes", (double)c->notes) &&
             cJSON_AddNumberToObject(counter, "rests", (double)c->rests) && cJSON_AddItemToObject(item, "counter_melody", counter);
        if (!ok) {
            cJSON_Delete(counter);
        }
    }
    if (ok && report->layer_count > 0) {
        static const char *const NAMES[] = {"chords", "bass", "arpeggio", "pad"};
        cJSON *layers = cJSON_CreateArray();
        ok = layers && cJSON_AddItemToObject(item, "layers", layers);
        if (!ok) {
            cJSON_Delete(layers);
        }
        for (size_t l = 0; ok && l < report->layer_count; l++) {
            const LinesLayerReport *r = &report->layers[l];
            cJSON *one = cJSON_CreateObject();
            ok = one && cJSON_AddStringToObject(one, "id", r->id) && cJSON_AddStringToObject(one, "layer", NAMES[r->layer]) &&
                 cJSON_AddNumberToObject(one, "spans", (double)r->spans) && cJSON_AddNumberToObject(one, "empty", (double)r->empty) &&
                 cJSON_AddItemToArray(layers, one);
            if (!ok) {
                cJSON_Delete(one);
            }
        }
    }
    if (ok && report->has_drums) {
        const LinesDrumsReport *d = &report->drums;
        cJSON *drums = cJSON_CreateObject();
        ok = drums && cJSON_AddStringToObject(drums, "groove", d->groove) && cJSON_AddNumberToObject(drums, "bars", (double)d->bars) &&
             cJSON_AddNumberToObject(drums, "notes", (double)d->notes) && cJSON_AddItemToObject(item, "drums", drums);
        if (!ok) {
            cJSON_Delete(drums);
        }
    }
    if (!ok) {
        cJSON_Delete(item);
        return NULL;
    }
    return item;
}
