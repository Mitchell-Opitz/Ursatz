/* The knowledge.extract query (R-793, P73 B7): an accompaniment pattern read out of John Field's Nocturne 1 (bars 2 to 5 of the left hand), the
 * refusals with their paths, and the extraction of a library piece. Runs in its own working directory. */

#include "api_harness.h"

#include <assert.h>

#include <ursatz_test.h>

#define FIELD URSATZ_FIXTURES_DIR "/scores/field-1.musicxml"

static void test_path(void) {
    WorkshopReply reply;
    UrsatzError error;
    char params[1024];
    snprintf(params, sizeof(params), "{\"path\":\"%s\",\"part\":0,\"staff\":1,\"bars\":\"2-5\",\"name\":\"field-left-hand\"}", FIELD);
    check(query("knowledge.extract", params, &reply, &error) == URSATZ_OK, "knowledge.extract reads the Field left hand");
    const cJSON *entry = member(reply.json, "entry");
    check(strcmp(str(entry, "id"), "user.pattern.field-left-hand") == 0 && strcmp(str(entry, "subtype"), "accompaniment") == 0, "the entry is user.pattern.field-left-hand, an accompaniment");
    const cJSON *content = member(entry, "content");
    const cJSON *row = member(member(content, "by_meter"), "6/8");
    check(strcmp(str(content, "grid"), "eighth") == 0 && cJSON_IsTrue(member(content, "compound")) && cJSON_GetArraySize(row) == 6, "an eighth grid and a 6/8 row of six steps");
    check(strcmp(str(cJSON_GetArrayItem(row, 0), "role"), "root") == 0 && member(cJSON_GetArrayItem(row, 0), "octave")->valueint == 0, "the row starts on the root at octave 0");
    workshop_reply_destroy(&reply);

    snprintf(params, sizeof(params), "{\"path\":\"%s\",\"part\":0,\"staff\":1,\"bars\":\"2-5\",\"name\":\"field-pad\",\"layer\":\"pad\"}", FIELD);
    check(query("knowledge.extract", params, &reply, &error) == URSATZ_OK && strcmp(str(member(member(reply.json, "entry"), "content"), "layer"), "pad") == 0, "a layer given wins over the guess");
    workshop_reply_destroy(&reply);
}

static void test_refusals(void) {
    WorkshopReply reply;
    UrsatzError error;
    char params[1024];
    check(query("knowledge.extract", "{\"bars\":\"2-5\",\"name\":\"x\"}", &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/params") == 0, "neither a path nor a piece is refused at /params");
    workshop_reply_destroy(&reply);
    snprintf(params, sizeof(params), "{\"path\":\"%s\",\"piece\":\"x\",\"bars\":\"2-5\",\"name\":\"x\"}", FIELD);
    check(query("knowledge.extract", params, &reply, &error) == URSATZ_ERR_REQUEST, "both a path and a piece are refused");
    workshop_reply_destroy(&reply);
    snprintf(params, sizeof(params), "{\"path\":\"%s\",\"part\":0,\"staff\":1,\"bars\":\"5-2\",\"name\":\"x\"}", FIELD);
    check(query("knowledge.extract", params, &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/bars") == 0, "bars out of order are refused at /bars");
    workshop_reply_destroy(&reply);
    snprintf(params, sizeof(params), "{\"path\":\"%s\",\"part\":0,\"staff\":1,\"bars\":\"2-5\",\"name\":\"Bad Name\"}", FIELD);
    check(query("knowledge.extract", params, &reply, &error) == URSATZ_ERR_REQUEST && strcmp(error.path, "/name") == 0, "a name with capitals is refused at /name");
    workshop_reply_destroy(&reply);
    check(query("knowledge.extract", "{\"path\":\"/no/such/file.mid\",\"part\":0,\"bars\":\"1-2\",\"name\":\"x\"}", &reply, &error) == URSATZ_ERR_NOT_FOUND, "a file that is not there is not found");
    workshop_reply_destroy(&reply);
    check(query("knowledge.extract", "{\"piece\":\"no-such-piece\",\"part\":0,\"bars\":\"1-2\",\"name\":\"x\"}", &reply, &error) == URSATZ_ERR_NOT_FOUND &&
              strcmp(error.path, "/params/piece") == 0,
          "a library piece that is not there is not found at /params/piece");
    workshop_reply_destroy(&reply);
}

int main(void) {
    if (!harness_open(18999)) {
        return 1;
    }
    test_path();
    test_refusals();
    harness_close();
    return test_finish("workshop_extract");
}
