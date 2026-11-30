#ifndef WORKSHOP_COMPOSITION_PRESETS_H
#define WORKSHOP_COMPOSITION_PRESETS_H

/*
 * Her transformation presets (K14, R-809, R-810): knowledge entries of kind `preset`, subtype `transformation`, that hold what a motif's variant is made
 * for: operations, mode, tempo, register, preferences and accompaniment. A preset is kept like any entry, listed, and applied to a motif or a theme.
 */

#include <stdbool.h>
#include <stddef.h>

#include <cJSON.h>

/*
 * Checks a knowledge entry of kind `preset`: its subtype is `transformation` (`/subtype`) and its `content` reads as the Composer's validate kind `preset`
 * reads it. Any other kind is accepted unread. On a refusal false, with the place relative to the entry in path (`/content/register`: the Composer's own
 * path under `/content`) and the reason in message.
 */
bool workshop_preset_entry_check(const cJSON *entry, char *path, size_t path_size, char *message, size_t message_size);

/* `{"presets": [{"id", "name", "content", "user"}]}`: every entry of kind `preset` of the workshop's snapshot, in id order; `user` is true for her own
 * (user.preset.*). NULL on allocation failure; the caller deletes it. */
cJSON *workshop_presets_list(void);

#endif /* WORKSHOP_COMPOSITION_PRESETS_H */
