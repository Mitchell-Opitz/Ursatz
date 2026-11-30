#ifndef WORKSHOP_COMBINE_H
#define WORKSHOP_COMBINE_H

#include <cJSON.h>

#include <common/status.h>

/*
 * Combined motifs (R-808, K10's join): a new motif made from the segments of two to four motifs. params.parts is 2 to 4 of {item_id,
 * version (default the item's current), segment (a label, {first, last} or absent), transpose (-7 to 7, default 0)}; every part is an
 * analyzed full melodic motif in the first part's meter and key. The Composer's combine entry makes the notes.
 */

/* The joined motif without saving it: {"body": <the motif version body>, "derivation": "<text>"} in *document. On a failure *http_status is the status to
 * answer; a Composer refusal keeps its path, moved under /params (/parts/1/segment becomes /params/parts/1/segment). */
UrsatzStatus workshop_combine_preview(const cJSON *params, cJSON **document, int *http_status, UrsatzError *error);

/* Saves the join as a motif item: params.name (1 to 200 characters) required, params.project_id (default the first part's), params.note
 * (default the derivation). The new item in *item. */
UrsatzStatus workshop_combine_save(const cJSON *params, cJSON **item, UrsatzError *error);

#endif /* WORKSHOP_COMBINE_H */
