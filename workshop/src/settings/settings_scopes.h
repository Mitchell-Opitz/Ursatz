#ifndef WORKSHOP_SETTINGS_SCOPES_H
#define WORKSHOP_SETTINGS_SCOPES_H

/*
 * The scope files of the settings (R-671, R-676): a taste profile (settings/taste/<name>.json), a style's, a project's and an item's
 * (format ursatz-settings). A scope is named "taste:<name>", "style:<id>", "project:<id>", "item:<id>" or "section:<item id>/<section id>"
 * (R-802: the melody and development settings of one section of a piece, a section id of 1 to 15 characters); an item's file is in its
 * project's folder, so the project is looked up. A missing file is an empty scope: {scope, values: {}}.
 */

#include <stdbool.h>
#include <stddef.h>

#include <cJSON.h>

#include <common/status.h>

#include "items/txn.h"

typedef enum {
    WORKSHOP_SCOPE_TASTE,
    WORKSHOP_SCOPE_STYLE,
    WORKSHOP_SCOPE_PROJECT,
    WORKSHOP_SCOPE_ITEM,
    WORKSHOP_SCOPE_SECTION
} WorkshopScopeKind;

/* The longest section id (a section's id is 1 to 15 characters, as section.json allows). */
#define WORKSHOP_SECTION_ID_MAX 15

/* Splits "section:<item>/<section>" into its item id and section id (at most size - 1 bytes each). False for text that is none. */
bool workshop_scope_section_parse(const char *scope, char *item, size_t item_size, char *section, size_t section_size);

/* Whether a scope of this kind takes the setting key: a section scope takes only the melody. and development. keys, every other kind any. */
bool workshop_scope_key_ok(WorkshopScopeKind kind, const char *key);

/* Splits "kind:id": the kind and the id (at most size - 1 bytes; a section scope's id is "<item>/<section>"). False for text that is none or an id the layout refuses. */
bool workshop_scope_parse(const char *scope, WorkshopScopeKind *kind, char *id, size_t size);

/* The path (relative to the data folder) of the scope's file. NOT_FOUND when the style, project or item the scope names does not exist
 * (a taste profile need not); REQUEST for text that is no scope. */
UrsatzStatus workshop_scope_path(const char *scope, char *path, size_t size, UrsatzError *error);

/* The scope's file, stripped of its format members, or the empty scope when the file is absent. *out is the caller's. */
UrsatzStatus workshop_scope_read(const char *scope, cJSON **out, UrsatzError *error);

/*
 * The rules of a scope file (R-676): overrides and off only in a project or item file, `project` in off only in an item file, taste never
 * in a taste file, kept only in a taste file. A section file (R-802) holds values and overrides: its values keys are melody. or development.
 * keys, and it has no off, taste or kept. REQUEST at where (the path of the member) otherwise.
 */
UrsatzStatus workshop_scope_check(const cJSON *file, WorkshopScopeKind kind, const char *where, UrsatzError *error);

/* Checks file (the scope's content, stripped) and stages it as the scope's file in the open transaction. */
UrsatzStatus workshop_scope_stage(WorkshopTxn *txn, const char *scope, cJSON *file, UrsatzError *error);

/* {tastes: [names], styles: [ids], projects: [ids], items: [ids], sections: ["<item>/<section>"]} of the scope files present. */
UrsatzStatus workshop_scope_list(cJSON **out, UrsatzError *error);

#endif
