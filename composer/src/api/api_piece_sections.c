#include <stdio.h>
#include <string.h>

#include <cJSON.h>

#include "api/api_construction.h"
#include "api/api_internal.h"
#include "api/api_piece.h"

/*
 * A piece section's own accompaniment (R-834, docs/piece-request.md): the member `accompaniment` of a game loop section and of an overlay of a
 * sized form, `{"pattern": <a name or a K11 accompaniment entry id>}`, written for that section in place of the piece's.
 */

UrsatzStatus api_read_section_accompaniment(const cJSON *item, const char *path, const PieceSpec *request, PieceSection *section,
                                            UrsatzError *error) {
    const cJSON *accompaniment = cJSON_GetObjectItemCaseSensitive(item, "accompaniment");
    if (accompaniment == NULL || cJSON_IsNull(accompaniment)) {
        return URSATZ_OK;
    }
    char member[512];
    snprintf(member, sizeof member, "%.480s/accompaniment", path);
    if (!cJSON_IsObject(accompaniment)) {
        return api_fail(error, URSATZ_ERR_REQUEST, member, "a section's \"accompaniment\" must be null or {\"pattern\": ...}");
    }
    const char *pattern = NULL;
    if (!api_request_string(accompaniment, member, "pattern", true, &pattern, error)) {
        return URSATZ_ERR_REQUEST;
    }
    if (strcmp(pattern, "motive") == 0) {
        return api_fail(error, URSATZ_ERR_REQUEST, member, "a section's accompaniment cannot be a motif");
    }
    if (section->description.accent_count > 0) {
        return api_fail(error, URSATZ_ERR_REQUEST, member, "an accented section is written in hits; leave out its accompaniment");
    }
    if (request->request.has_voicing) {
        return api_fail(error, URSATZ_ERR_REQUEST, member, "the piece's voicing writes the inner voices; leave out the section's accompaniment");
    }
    UrsatzStatus read = api_read_accompaniment(pattern, NULL, request->meter_text, &request->request.meter, request->knowledge,
                                               &section->accompaniment, error);
    if (read != URSATZ_OK) {
        snprintf(error->path, sizeof error->path, "%.*s", (int)sizeof(error->path) - 1, member);
        return read;
    }
    section->has_accompaniment = true;
    return URSATZ_OK;
}
