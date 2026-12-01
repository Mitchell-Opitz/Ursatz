#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <ursatz_analyzer/analyzer_api.h>

#include "test_knowledge.h"
#include "ursatz_test.h"

/*
 * Pattern extraction (R-793, P73 B6): John Field's Nocturne 1 left hand (12/8, written as the 6/8 row) and the bass of ref-1-megaman (4/4,
 * eighths) come out as K11 accompaniment entries whose steps name chord roles; each entry loads in the knowledge loader; the refusals. About 1 s,
 * so it is in the fast set. In the fixture the left hand is staff 1 of part 0 (the file numbers its five staves from the top voice down).
 */

#define FIELD URSATZ_FIXTURES_DIR "/scores/field-1.musicxml"
#define MEGAMAN URSATZ_COMPOSER_FIXTURES_DIR "/references/ref-1-megaman.mid"

static cJSON *extract_status(const char *path, size_t part, int staff, size_t first, size_t last, const char *name, const char *layer,
                             UrsatzStatus *status, char *message, size_t size) {
    AnalyzerExtractOptions options = {part, staff, first, last, name, layer};
    UrsatzError error;
    memset(&error, 0, sizeof error);
    char *json = NULL;
    *status = analyzer_extract_pattern(path, &options, test_knowledge(), &json, &error);
    if (message) {
        snprintf(message, size, "%s", error.message);
    }
    if (*status != URSATZ_OK) {
        assert(json == NULL);
        return NULL;
    }
    cJSON *entry = cJSON_Parse(json);
    free(json);
    assert(entry);
    return entry;
}

static cJSON *extract(const char *path, size_t part, int staff, size_t first, size_t last, const char *name, const char *layer) {
    UrsatzStatus status;
    char message[512];
    cJSON *entry = extract_status(path, part, staff, first, last, name, layer, &status, message, sizeof message);
    if (!entry) {
        fprintf(stderr, "extract %s: %s\n", path, message);
    }
    assert(entry);
    return entry;
}

/* The entry as the knowledge loader reads it (a user file): true when it loads and holds the accompaniment entry. */
static bool loads(const cJSON *entry, const char *id) {
    char *text = cJSON_PrintUnformatted(entry);
    size_t size = strlen(text) + 160;
    char *document = malloc(size);
    snprintf(document, size, "{\"schema\":\"ursatz-knowledge\",\"schema_version\":1,\"source\":\"user\",\"entries\":[%s]}", text);
    KnowledgeUserFile file = {"extracted.json", document};
    KnowledgeSnapshot *snapshot = NULL;
    char message[256];
    bool ok = knowledge_snapshot_build(&file, 1, &snapshot, message, sizeof message) == KNOWLEDGE_OK;
    if (ok) {
        const PatternEntry *pattern = knowledge_snapshot_pattern(snapshot, id);
        ok = pattern != NULL && pattern->kind == PATTERN_KIND_ACCOMPANIMENT;
        knowledge_snapshot_destroy(snapshot);
    } else {
        fprintf(stderr, "%s\n", message);
    }
    cJSON_free(text);
    free(document);
    return ok;
}

static const cJSON *content_of(const cJSON *entry, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(entry, "content"), name);
}

/* The step at `index` of an array is a role step of the role with at least this octave (exactly it when exact). */
static bool role_at(const cJSON *steps, int index, const char *role, int octave, bool exact) {
    const cJSON *step = cJSON_GetArrayItem(steps, index);
    const cJSON *word = cJSON_GetObjectItemCaseSensitive(step, "role");
    const cJSON *found = cJSON_GetObjectItemCaseSensitive(step, "octave");
    return cJSON_IsString(word) && strcmp(word->valuestring, role) == 0 && cJSON_IsNumber(found) &&
           (exact ? found->valueint == octave : found->valueint >= octave);
}

/* John Field's Nocturne 1: the left hand (staff 1 of the file) of bars 2 to 5, 12/8 read as two 6/8 halves, each half a broken chord. */
static cJSON *test_field(void) {
    cJSON *entry = extract(FIELD, 0, 1, 2, 5, "field-left-hand", NULL);
    assert(strcmp(cJSON_GetObjectItemCaseSensitive(entry, "id")->valuestring, "user.pattern.field-left-hand") == 0);
    assert(strcmp(cJSON_GetObjectItemCaseSensitive(entry, "kind")->valuestring, "pattern") == 0);
    assert(strcmp(cJSON_GetObjectItemCaseSensitive(entry, "subtype")->valuestring, "accompaniment") == 0);
    assert(strcmp(content_of(entry, "grid")->valuestring, "eighth") == 0 && cJSON_IsTrue(content_of(entry, "compound")));
    const cJSON *row = cJSON_GetObjectItemCaseSensitive(content_of(entry, "by_meter"), "6/8");
    assert(cJSON_GetArraySize(row) == 6 && cJSON_GetArraySize(content_of(entry, "steps")) == 6);
    assert(role_at(row, 0, "root", 0, true));
    bool fifth = false;
    bool third = false;
    for (int i = 0; i < 6; i++) {
        fifth = fifth || role_at(row, i, "fifth", 1, false);
        third = third || role_at(row, i, "third", 1, false);
    }
    assert(fifth && third);
    assert(strcmp(content_of(entry, "layer")->valuestring, "arpeggio") == 0); /* the mean pitch is over 55 and the grid is eighths */
    const cJSON *citation = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(entry, "citations"), 0);
    assert(strcmp(cJSON_GetObjectItemCaseSensitive(citation, "section")->valuestring, "field-1.musicxml") == 0);
    assert(strcmp(cJSON_GetObjectItemCaseSensitive(citation, "note")->valuestring, "bars 2 to 5, part 0, staff 1") == 0);
    assert(loads(entry, "user.pattern.field-left-hand"));
    return entry;
}

/* The stream of the MIDI file with the lowest mean pitch. */
static size_t lowest_stream(const char *path) {
    ImportedScore score;
    UrsatzError error;
    memset(&score, 0, sizeof score);
    assert(analyzer_import_file(path, IMPORTED_FORMAT_AUTO, &score, &error) == URSATZ_OK);
    AnalyzerPlayback playback;
    memset(&playback, 0, sizeof playback);
    assert(analyzer_playback_build(&score, &playback) == URSATZ_OK);
    double sum[64] = {0};
    size_t count[64] = {0};
    for (size_t i = 0; i < playback.note_count; i++) {
        assert(playback.notes[i].part < 64);
        sum[playback.notes[i].part] += playback.notes[i].midi;
        count[playback.notes[i].part]++;
    }
    size_t best = 64;
    for (size_t part = 0; part < 64; part++) {
        if (count[part] > 0 && (best == 64 || sum[part] / (double)count[part] < sum[best] / (double)count[best])) {
            best = part;
        }
    }
    assert(best < 64);
    analyzer_playback_destroy(&playback);
    imported_score_destroy(&score);
    return best;
}

/* ref-1-megaman: the bass of bars 1 to 4 plays the root on the beat and an octave up on the off-beat eighths. */
static cJSON *test_megaman(void) {
    size_t part = lowest_stream(MEGAMAN);
    cJSON *entry = extract(MEGAMAN, part, -1, 1, 4, "megaman-bass", NULL);
    assert(strcmp(content_of(entry, "grid")->valuestring, "eighth") == 0 && strcmp(content_of(entry, "layer")->valuestring, "bass") == 0);
    assert(!cJSON_IsTrue(content_of(entry, "compound")));
    const cJSON *row = cJSON_GetObjectItemCaseSensitive(content_of(entry, "by_meter"), "4/4");
    assert(cJSON_GetArraySize(row) >= 2 && cJSON_GetArraySize(row) <= 8);
    for (int i = 1; i < cJSON_GetArraySize(row); i += 2) {
        assert(role_at(row, i, "root", 1, false));
    }
    assert(loads(entry, "user.pattern.megaman-bass"));
    return entry;
}

static void test_refusals(void) {
    UrsatzStatus status;
    char message[512];
    assert(extract_status(FIELD, 0, 1, 2, 5, "Not A Name", NULL, &status, message, sizeof message) == NULL && status == URSATZ_ERR_REQUEST);
    assert(extract_status(FIELD, 0, 1, 2, 5, "", NULL, &status, message, sizeof message) == NULL && status == URSATZ_ERR_REQUEST);
    assert(extract_status(FIELD, 0, 1, 2, 5, "x", "drums", &status, message, sizeof message) == NULL && status == URSATZ_ERR_REQUEST);
    assert(extract_status(FIELD, 0, 1, 5, 2, "x", NULL, &status, message, sizeof message) == NULL && status == URSATZ_ERR_REQUEST);
    assert(extract_status(FIELD, 0, 1, 0, 2, "x", NULL, &status, message, sizeof message) == NULL && status == URSATZ_ERR_REQUEST);
    assert(extract_status(FIELD, 7, 1, 2, 5, "x", NULL, &status, message, sizeof message) == NULL && status == URSATZ_ERR_REQUEST);
    assert(strstr(message, "has no note"));
    assert(extract_status(FIELD "-missing", 0, 1, 2, 5, "x", NULL, &status, message, sizeof message) == NULL && status == URSATZ_ERR_NOT_FOUND);
    /* a layer given wins over the guess */
    cJSON *entry = extract(FIELD, 0, 1, 2, 5, "field-pad", "pad");
    assert(strcmp(content_of(entry, "layer")->valuestring, "pad") == 0);
    cJSON_Delete(entry);
}

int main(void) {
    cJSON_Delete(test_field());
    cJSON_Delete(test_megaman());
    test_refusals();
    printf("test_extract_pattern: ok\n");
    return 0;
}
