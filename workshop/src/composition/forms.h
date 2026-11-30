#ifndef WORKSHOP_COMPOSITION_FORMS_H
#define WORKSHOP_COMPOSITION_FORMS_H

/*
 * Her forms (K9, R-803, R-804): knowledge entries of kind `form`, subtype `loop`, that hold the structure of a game loop: the meter and the sections, each with
 * the members of a piece request's section (R-605) and no fill. A form is kept from a piece version, listed, and a piece is made from one.
 */

#include <stdbool.h>
#include <stddef.h>

#include <cJSON.h>

/*
 * Checks a knowledge entry of kind `form`: `content.meter` one of 2/4, 3/4, 4/4 and 6/8, `content.sections` 1 to 32 objects with distinct ids, each read as a piece
 * request's section by the library's section codec (SECTION_USE_REQUEST). Any other kind is accepted unread. On a refusal false, with the place relative to the
 * entry ("/content/sections/<i>" and the codec's member) in path and the reason in message.
 */
bool workshop_form_entry_check(const cJSON *entry, char *path, size_t path_size, char *message, size_t message_size);

/*
 * The content of a form entry from a piece's request (R-804): `{"meter", "sections"}`, each section as the request's section codec writes it without its fill.
 * Only a game loop (schema_version 1, or form "game-loop") has sections of its own: any other request is refused ("only a game loop's sections make a form"). A
 * `{tonic, material}` region becomes `{relation, anchor: "home"}` when the first relation of the workshop's snapshot (in id order) that resolves from the
 * request's key to that region gives it. On OK *content is the caller's; otherwise false with the reason in message and the place in path (relative to the params).
 */
bool workshop_form_content_from_request(const cJSON *request, cJSON **content, char *path, size_t path_size, char *message, size_t message_size);

#endif
