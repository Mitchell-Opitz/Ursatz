#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <ursatz_composer/composer_api.h>

#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

/*
 * composer_api_combine (B1 of P72, R-808): the Knight and the Hornet joined by segment, by label and whole, the members of
 * the response, and every refusal path. Each request and response is written beside the test, for the schema test.
 */

#define KNIGHT "1:e 3:e 5:e 3:e 1:q 5:q"
#define HORNET "5:q 6:e 5:e 4:q 3:q 2:e 3:e 4:e 2:e 7,:h"

static void write_pair(const char *tag, const char *request, const ComposerResponse *response) {
    char path[160];
    snprintf(path, sizeof path, "api_combine_request_%s.json", tag);
    test_write_text(path, request);
    snprintf(path, sizeof path, "api_combine_response_%s.json", tag);
    test_write_text(path, response->json);
}

static cJSON *part_json(const char *degrees, const char *segment_json, int transpose) {
    cJSON *part = cJSON_CreateObject();
    cJSON *input = cJSON_AddObjectToObject(part, "input");
    assert(input && cJSON_AddStringToObject(input, "format", "degrees") && cJSON_AddStringToObject(input, "text", degrees));
    if (segment_json) {
        cJSON *segment = cJSON_Parse(segment_json);
        assert(segment && cJSON_AddItemToObject(part, "segment", segment));
    }
    if (transpose != 0) {
        assert(cJSON_AddNumberToObject(part, "transpose", transpose));
    }
    return part;
}

/* The request: meter 4/4, key C minor, and the parts given. */
static cJSON *request_json(cJSON *first, cJSON *second) {
    cJSON *request = cJSON_CreateObject();
    assert(cJSON_AddStringToObject(request, "meter", "4/4") && cJSON_AddStringToObject(request, "key", "C minor"));
    cJSON *parts = cJSON_AddArrayToObject(request, "parts");
    assert(parts);
    if (first) {
        cJSON_AddItemToArray(parts, first);
    }
    if (second) {
        cJSON_AddItemToArray(parts, second);
    }
    return request;
}

static char *print(cJSON *request) {
    char *text = cJSON_PrintUnformatted(request);
    assert(text);
    cJSON_Delete(request);
    return text;
}

static void expect_refused(const char *what, char *request, const char *path, const char *message_part) {
    ComposerResponse response;
    UrsatzStatus status = composer_api_combine(test_context(), request, NULL, &response);
    if (status != URSATZ_ERR_REQUEST || strcmp(response.error.path, path) != 0 || !strstr(response.error.message, message_part)) {
        fprintf(stderr, "%s: status %d, path \"%s\", message \"%s\"\n", what, (int)status, response.error.path,
                response.error.message);
    }
    assert(status == URSATZ_ERR_REQUEST);
    assert(strcmp(response.error.path, path) == 0);
    assert(strstr(response.error.message, message_part));
    composer_response_destroy(&response);
    free(request);
}

static const cJSON *member(const cJSON *object, const char *name) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(object, name);
    assert(item);
    return item;
}

static void test_by_indices(void) {
    char *request = print(request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, "{\"first\": 5, \"last\": 9}", 0)));
    ComposerResponse response;
    assert(composer_api_combine(test_context(), request, NULL, &response) == URSATZ_OK);
    write_pair("indices", request, &response);
    cJSON *document = cJSON_Parse(response.json);
    assert(document);
    const cJSON *motive = member(document, "motive");
    assert(cJSON_IsObject(member(motive, "analysis")));
    assert(cJSON_IsObject(member(motive, "motive")));
    const cJSON *notes = member(member(motive, "motive"), "notes");
    assert(cJSON_IsArray(notes) && cJSON_GetArraySize(notes) == 11);
    const cJSON *parts = member(document, "parts");
    assert(cJSON_GetArraySize(parts) == 2);
    const cJSON *first = cJSON_GetArrayItem(parts, 0);
    const cJSON *second = cJSON_GetArrayItem(parts, 1);
    assert(cJSON_IsNull(member(first, "segment")) && member(first, "first")->valueint == 0 && member(first, "last")->valueint == 5);
    assert(strcmp(member(first, "start")->valuestring, "0") == 0 && member(first, "notes")->valueint == 6);
    assert(cJSON_IsNull(member(second, "segment")) && member(second, "first")->valueint == 5 && member(second, "last")->valueint == 9);
    assert(strcmp(member(second, "start")->valuestring, "4") == 0 && member(second, "notes")->valueint == 5);
    assert(member(second, "transpose")->valueint == 0);
    assert(strcmp(member(document, "derivation")->valuestring, "all of part 1 then notes 5 to 9 of part 2") == 0);
    cJSON_Delete(document);
    composer_response_destroy(&response);
    free(request);
}

static void test_by_label(void) {
    /* The Hornet's proposed segments are its two bars: a (notes 0 to 4) and b (notes 5 to 9). */
    char *request = print(request_json(part_json(KNIGHT, "null", 0), part_json(HORNET, "\"b\"", 2)));
    ComposerResponse response;
    assert(composer_api_combine(test_context(), request, NULL, &response) == URSATZ_OK);
    write_pair("label", request, &response);
    cJSON *document = cJSON_Parse(response.json);
    assert(document);
    const cJSON *second = cJSON_GetArrayItem(member(document, "parts"), 1);
    assert(strcmp(member(second, "segment")->valuestring, "b") == 0 && member(second, "first")->valueint == 5 &&
           member(second, "last")->valueint == 9 && member(second, "transpose")->valueint == 2);
    assert(strcmp(member(document, "derivation")->valuestring, "all of part 1 then b of part 2") == 0);
    cJSON_Delete(document);
    composer_response_destroy(&response);
    free(request);

    /* The same join by label and by indices composes the same motive. */
    char *by_label = print(request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, "\"b\"", 0)));
    char *by_index = print(request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, "{\"first\": 5, \"last\": 9}", 0)));
    ComposerResponse one;
    ComposerResponse two;
    assert(composer_api_combine(test_context(), by_label, NULL, &one) == URSATZ_OK);
    assert(composer_api_combine(test_context(), by_index, NULL, &two) == URSATZ_OK);
    cJSON *a = cJSON_Parse(one.json);
    cJSON *b = cJSON_Parse(two.json);
    assert(a && b && cJSON_Compare(member(a, "motive"), member(b, "motive"), true));
    cJSON_Delete(a);
    cJSON_Delete(b);
    composer_response_destroy(&one);
    composer_response_destroy(&two);
    free(by_label);
    free(by_index);
}

static void test_refusals(void) {
    /* No meter. */
    cJSON *request = request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, NULL, 0));
    cJSON_DeleteItemFromObjectCaseSensitive(request, "meter");
    expect_refused("no meter", print(request), "/meter", "meter is required");

    /* Parts: one, five, none, not an array. */
    expect_refused("one part", print(request_json(part_json(KNIGHT, NULL, 0), NULL)), "/parts", "a join takes 2 to 4 parts");
    request = request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, NULL, 0));
    cJSON *parts = cJSON_GetObjectItemCaseSensitive(request, "parts");
    for (int i = 0; i < 3; i++) {
        cJSON_AddItemToArray(parts, part_json(KNIGHT, NULL, 0));
    }
    expect_refused("five parts", print(request), "/parts", "a join takes 2 to 4 parts");
    request = request_json(NULL, NULL);
    cJSON_DeleteItemFromObjectCaseSensitive(request, "parts");
    expect_refused("no parts", print(request), "/parts", "a join takes 2 to 4 parts");

    /* A part that is not an object; a part with its own meter, key or role. */
    request = request_json(part_json(KNIGHT, NULL, 0), cJSON_CreateString("x"));
    expect_refused("part not an object", print(request), "/parts/1", "a part must be a motive request");
    static const char *const OWN[] = {"meter", "key", "role"};
    for (size_t i = 0; i < 3; i++) {
        cJSON *part = part_json(HORNET, NULL, 0);
        assert(cJSON_AddStringToObject(part, OWN[i], i == 2 ? "melodic" : (i == 0 ? "3/4" : "C major")));
        char path[32];
        snprintf(path, sizeof path, "/parts/1/%s", OWN[i]);
        expect_refused("own member", print(request_json(part_json(KNIGHT, NULL, 0), part)), path,
                       "read in the request's meter and key");
    }

    /* A segment: an unknown label, a bad shape, one note, past the end. */
    expect_refused("unknown label", print(request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, "\"z\"", 0))),
                   "/parts/1/segment", "no segment 'z': the motive's segments are a, b");
    expect_refused("segment shape", print(request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, "{\"first\": 5}", 0))),
                   "/parts/1/segment", "segment must be a label");
    expect_refused("one-note segment", print(request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, "{\"first\": 3, \"last\": 3}", 0))),
                   "/parts/1/segment", "2 or more notes");
    expect_refused("past the end", print(request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, "{\"first\": 5, \"last\": 40}", 0))),
                   "/parts/1/segment", "2 or more notes");

    /* A transposition: out of range, not whole. */
    expect_refused("transpose 8", print(request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, NULL, 8))),
                   "/parts/1/transpose", "from -7 to 7");
    request = request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, NULL, 0));
    cJSON *second = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(request, "parts"), 1);
    assert(cJSON_AddNumberToObject(second, "transpose", 1.5));
    expect_refused("transpose 1.5", print(request), "/parts/1/transpose", "whole number from -7 to 7");

    /* A rhythm-only part has no notes to join. */
    cJSON *rhythm = part_json("x:q x:q x:h", NULL, 0);
    cJSON_ReplaceItemInObjectCaseSensitive(cJSON_GetObjectItemCaseSensitive(rhythm, "input"), "format", cJSON_CreateString("rhythm"));
    expect_refused("rhythm part", print(request_json(part_json(KNIGHT, NULL, 0), rhythm)), "/parts/1", "full melodic motive");

    /* Too many notes: four parts of 17 sixteenths. */
    const char *run = "1:s 2:s 3:s 4:s 5:s 4:s 3:s 2:s 1:s 2:s 3:s 4:s 5:s 4:s 3:s 2:s 1:s";
    request = request_json(part_json(run, NULL, 0), part_json(run, NULL, 0));
    parts = cJSON_GetObjectItemCaseSensitive(request, "parts");
    cJSON_AddItemToArray(parts, part_json(run, NULL, 0));
    cJSON_AddItemToArray(parts, part_json(run, NULL, 0));
    expect_refused("65 notes", print(request), "/parts", "the joined motive has 68 notes; a motive holds 64");
}

static void test_without_knowledge(void) {
    ComposerResponse response;
    char *request = print(request_json(part_json(KNIGHT, NULL, 0), part_json(HORNET, NULL, 0)));
    assert(composer_api_combine(NULL, request, NULL, &response) == URSATZ_ERR_REQUEST);
    composer_response_destroy(&response);
    assert(composer_api_combine(test_context(), "not json", NULL, &response) == URSATZ_ERR_REQUEST);
    composer_response_destroy(&response);
    free(request);
}

int main(void) {
    test_by_indices();
    test_by_label();
    test_refusals();
    test_without_knowledge();
    return 0;
}
