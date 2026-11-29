#ifndef URSATZ_COMPOSER_CLI_LISTEN_HEARD_H
#define URSATZ_COMPOSER_CLI_LISTEN_HEARD_H

#include <stddef.h>

#include <cJSON.h>

/*
 * The heard file of `listen --heard` (R-790): a JSON Lines file with one motive document (the motive JSON format) on each line, the motifs
 * Michelle has heard. A batch builds its motifs unlike them, and appends the motifs it wrote.
 */

/* The last `limit` motive documents of the file as a JSON array (*out, the caller deletes it); a missing file is an empty array. A line that is not
   a JSON object is a usage error: 0, or the status after printing why not. */
int listen_heard_read(const char *path, size_t limit, cJSON **out);

/* Appends the motive documents (an array) to the file, one line each; the file is written whole beside its name and renamed, so a reader sees the old
   file or the new one. 0, or the status after printing why not. */
int listen_heard_append(const char *path, const cJSON *motives);

/* A copy of the settings (NULL: none) with candidates.variety at 20 when it is 0 or absent: a heard batch is always varied. The caller deletes it;
   NULL when memory ran out. */
cJSON *listen_heard_settings(const cJSON *preferences);

#endif
