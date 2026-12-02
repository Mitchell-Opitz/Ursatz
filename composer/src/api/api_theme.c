#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <theory/harmony/harmony_chord.h>

#include <ursatz_composer/composer.h>
#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/explain.h>
#include <ursatz_composer/export.h>
#include <ursatz_composer/grow.h>
#include <ursatz_composer/harmony_phrase.h>
#include <ursatz_composer/motive.h>
#include <plan/plan_json.h>
#include <ursatz_composer/render.h>

#include "api_grow.h"
#include "api_construction.h"
#include "api_style.h"
#include "api_internal.h"
#include "api_piece.h"
#include "api_piece.h"
#include "api_vocabulary.h"
#include "grow/grow_internal.h"
#include "structure/plan_util.h"
#include "piece/request_chords.h"
#include "structure/request_parse.h"
#include "util/util.h"

/*
 * The theme request (docs/theme-request.md, schema "ursatz-theme-request" version 2) as an API entry: the motives of the
 * request, its slots and ideas, the chords and the brief are read, the seeds are tried one after another, and the plan, the
 * result document, the MIDI file and the MusicXML are made in memory.
 */

#define THEME_MOTIVES API_THEME_MOTIVES_MAX
#define SCHEMA_NAME "ursatz-theme-request"

typedef struct {
    const cJSON *json;
    const char *id;
    size_t index;
} RequestMotive;

typedef struct {
    RequestMotive motives[THEME_MOTIVES];
    size_t motive_count;
    const cJSON *slot_motive[GROW_SLOT_COUNT]; /* the request motive of each slot, NULL for none */
    const char *slot_motive_id[GROW_SLOT_COUNT];
    size_t slot_motive_index[GROW_SLOT_COUNT];
    const cJSON *idea_motive[GROW_IDEA_COUNT]; /* the request motive of each idea with its own, NULL for none */
    const char *idea_motive_id[GROW_IDEA_COUNT];
    size_t idea_motive_index[GROW_IDEA_COUNT];
    const cJSON *accompaniment_motive; /* the "motive" member of an accompaniment of pattern "motive" */
    ApiTransform transform;            /* the request's transformation preset (R-809), as api_theme_transform read it */
} ThemeRequest;


/* The path of a request motive: "/motives/<index>". */
static void motive_path(char *out, size_t size, size_t index) {
    snprintf(out, size, "/motives/%zu", index);
}

/* The slots: each names a motive of the request (a motive may be in several slots), "basic" required. */
static UrsatzStatus read_slots(ThemeRequest *theme, const cJSON *request, bool blueprint, UrsatzError *error) {
    const cJSON *slots = cJSON_GetObjectItemCaseSensitive(request, "slots");
    if (blueprint && (!slots || cJSON_IsNull(slots))) {
        return URSATZ_OK; /* a blueprint draws its basic motive when it has no slot (R-743) */
    }
    if (!cJSON_IsObject(slots)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/slots", "the request needs \"slots\": {\"basic\": <motive id>, ...}");
    }
    for (const cJSON *entry = slots->child; entry; entry = entry->next) {
        bool known = false;
        for (int s = 0; s < GROW_SLOT_COUNT; s++) {
            known = known || strcmp(entry->string, grow_slot_name((GrowSlot)s)) == 0;
        }
        if (!known) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/slots",
                            "unknown slot '%s'; the slots are basic, contrasting, continuation and cadential", entry->string);
        }
    }
    for (int s = 0; s < GROW_SLOT_COUNT; s++) {
        const cJSON *named = cJSON_GetObjectItemCaseSensitive(slots, grow_slot_name((GrowSlot)s));
        char path[64];
        snprintf(path, sizeof path, "/slots/%s", grow_slot_name((GrowSlot)s));
        if (blueprint && s != GROW_SLOT_BASIC && named && !cJSON_IsNull(named)) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "a blueprint gives its idea motives per bar: only slots.basic is read beside it");
        }
        if (!named || cJSON_IsNull(named)) {
            if (s == GROW_SLOT_BASIC && !blueprint) {
                return api_fail(error, URSATZ_ERR_REQUEST, "/slots/basic", "the request needs a basic slot");
            }
            continue;
        }
        if (!cJSON_IsString(named)) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "slot '%s' must name a motive by its id", grow_slot_name((GrowSlot)s));
        }
        const RequestMotive *found = NULL;
        for (size_t m = 0; m < theme->motive_count; m++) {
            if (strcmp(theme->motives[m].id, named->valuestring) == 0) {
                found = &theme->motives[m];
            }
        }
        if (!found) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "slot '%s' names the motive '%s', which the request does not have",
                            grow_slot_name((GrowSlot)s), named->valuestring);
        }
        theme->slot_motive[s] = found->json;
        theme->slot_motive_id[s] = found->id;
        theme->slot_motive_index[s] = found->index;
    }
    return URSATZ_OK;
}

static const RequestMotive *find_motive(const ThemeRequest *theme, const char *id) {
    for (size_t m = 0; m < theme->motive_count; m++) {
        if (strcmp(theme->motives[m].id, id) == 0) {
            return &theme->motives[m];
        }
    }
    return NULL;
}

/* The ideas: each names, by its idea name, a motive of the request (or null for none). */
static UrsatzStatus read_ideas(ThemeRequest *theme, const cJSON *request, UrsatzError *error) {
    const cJSON *ideas = cJSON_GetObjectItemCaseSensitive(request, "ideas");
    if (!ideas || cJSON_IsNull(ideas)) {
        return URSATZ_OK;
    }
    if (!cJSON_IsObject(ideas)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/ideas", "\"ideas\" must be an object: {\"<idea name>\": <motive id>, ...}");
    }
    for (const cJSON *entry = ideas->child; entry; entry = entry->next) {
        char path[96];
        snprintf(path, sizeof path, "/ideas/%.80s", entry->string);
        int idea = -1;
        for (int k = 0; k < GROW_IDEA_COUNT; k++) {
            if (strcmp(entry->string, grow_idea_name((GrowIdea)k)) == 0) {
                idea = k;
            }
        }
        if (idea < 0) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/ideas", "unknown idea '%s' in \"ideas\"", entry->string);
        }
        if (cJSON_IsNull(entry)) {
            continue;
        }
        if (!cJSON_IsString(entry)) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "idea '%s' must name a motive by its id", entry->string);
        }
        const RequestMotive *found = find_motive(theme, entry->valuestring);
        if (!found) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "idea '%s' names the motive '%s', which the request does not have",
                            entry->string, entry->valuestring);
        }
        if (idea == GROW_IDEA_BASIC) {
            if (!theme->slot_motive[GROW_SLOT_BASIC] || theme->slot_motive[GROW_SLOT_BASIC] != found->json) {
                return api_fail(error, URSATZ_ERR_REQUEST, path,
                                "the basic idea is the basic slot; leave it out of \"ideas\" or name the motive of the "
                                "basic slot");
            }
            continue;
        }
        theme->idea_motive[idea] = found->json;
        theme->idea_motive_id[idea] = found->id;
        theme->idea_motive_index[idea] = found->index;
    }
    return URSATZ_OK;
}

/* Reads the motives, the slots and the ideas, and refuses saved forms and motive files, before anything is grown. */
static UrsatzStatus read_motives(ThemeRequest *theme, const cJSON *request, bool blueprint, UrsatzError *error) {
    const cJSON *motives = cJSON_GetObjectItemCaseSensitive(request, "motives");
    if (blueprint && (!motives || cJSON_IsNull(motives))) {
        /* A blueprint needs no motive (R-743); slots name motives, so they need some. */
        const cJSON *slots = cJSON_GetObjectItemCaseSensitive(request, "slots");
        return slots && !cJSON_IsNull(slots) ? api_fail(error, URSATZ_ERR_REQUEST, "/slots", "slots name motives: give \"motives\" too")
                                             : URSATZ_OK;
    }
    if (!cJSON_IsArray(motives) || cJSON_GetArraySize(motives) < 1 || cJSON_GetArraySize(motives) > THEME_MOTIVES) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/motives", "the request needs \"motives\": 1 to %d motives",
                        THEME_MOTIVES);
    }
    const cJSON *item = NULL;
    size_t index = 0;
    cJSON_ArrayForEach(item, motives) {
        const char *id;
        char path[48];
        motive_path(path, sizeof path, index);
        if (!cJSON_IsObject(item)) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "the request needs \"id\"");
        }
        if (!api_request_string(item, path, "id", true, &id, error)) {
            return URSATZ_ERR_REQUEST;
        }
        for (size_t m = 0; m < theme->motive_count; m++) {
            if (strcmp(theme->motives[m].id, id) == 0) {
                return api_fail(error, URSATZ_ERR_REQUEST, path, "the motive id '%s' is used twice", id);
            }
        }
        /* The caller reads a motive file; the request carries its content. */
        if (cJSON_GetObjectItemCaseSensitive(item, "path") || cJSON_GetObjectItemCaseSensitive(item, "file")) {
            const char *member = cJSON_GetObjectItemCaseSensitive(item, "path") ? "path" : "file";
            char member_path[64];
            snprintf(member_path, sizeof member_path, "%s/%s", path, member);
            return api_fail(error, URSATZ_ERR_REQUEST, member_path,
                            "motive '%s': a motive carries its content (\"degrees\"), not a file; the caller reads the file", id);
        }
        theme->motives[theme->motive_count].json = item;
        theme->motives[theme->motive_count].id = id;
        theme->motives[theme->motive_count].index = index;
        theme->motive_count++;
        index++;
    }
    UrsatzStatus status = read_slots(theme, request, blueprint, error);
    if (status == URSATZ_OK) {
        status = read_ideas(theme, request, error);
    }
    if (status != URSATZ_OK) {
        return status;
    }
    /* Saved forms are not read (R-207): the motives stage invents the forms. */
    for (size_t m = 0; m < theme->motive_count; m++) {
        const cJSON *forms = cJSON_GetObjectItemCaseSensitive(theme->motives[m].json, "forms");
        if (forms && !cJSON_IsNull(forms)) {
            char path[64];
            snprintf(path, sizeof path, "/motives/%zu/forms", theme->motives[m].index);
            return api_fail(error, URSATZ_ERR_REQUEST, path, "motive '%s': saved forms are no longer read; leave \"forms\" out",
                            theme->motives[m].id);
        }
    }
    return URSATZ_OK;
}

/*
 * A basic motif as long as the presentation or the antecedent fills that part whole: it leaves no contrasting or repeating
 * idea, so a contrasting slot or the motive of that idea is refused where it is given.
 */
static UrsatzStatus refuse_idea_beside_part(const GrowMaterial *material, const ThemeRequest *theme,
                                              const GrowSetup *setup, UrsatzError *error) {
    Motive basic;
    MotiveRelationStep step;
    size_t part_bars = setup->bars / 2;
    size_t basic_bars = setup->bars == 4 ? 1 : 2;
    if (setup->has_construction) {
        GrowConstructionBars of;
        grow_construction_bars(&setup->pairing, &setup->construction, &of);
        part_bars = of.beginning;
        basic_bars = setup->construction.idea_bars[GROW_IDEA_BASIC];
    } else if (setup->bars != 4 && setup->bars != 8) {
        return URSATZ_OK; /* a construction chosen at the build (R-469): grow_build_plan_checked checks the idea then */
    }
    Rational theme_bar;
    plan_meter_bar_length(&setup->meter, &theme_bar);
    if (!grow_part_basic_idea(&material->basic, theme_bar, part_bars, basic_bars,
                              setup->pairing.beginning, &basic, &step)) {
        return URSATZ_OK;
    }
    const char *part = setup->pairing.beginning == SECTION_BEGINNING_ANTECEDENT ? "antecedent" : "presentation";
    char path[96];
    if (theme->slot_motive[GROW_SLOT_CONTRASTING]) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/slots/contrasting",
                        "the basic motif fills the whole %s; leave the contrasting idea out", part);
    }
    for (int idea = GROW_IDEA_BASIC + 1; idea < GROW_IDEA_COUNT; idea++) {
        GrowPlace place;
        if (theme->idea_motive[idea] && grow_idea_place(&setup->pairing, (GrowIdea)idea, &place) &&
            place == GROW_PLACE_REPETITION) {
            snprintf(path, sizeof path, "/ideas/%.80s", grow_idea_name((GrowIdea)idea));
            return api_fail(error, URSATZ_ERR_REQUEST, path,
                            "the basic motif fills the whole %s; leave the contrasting idea out", part);
        }
    }
    return URSATZ_OK;
}

/*
 * The transformation preset applied to one motive the request gave (R-809): its operations through the registry's chain at the run's seed,
 * then its register in whole octaves. The steps as applied go into the echo's "motives". A refusal is at /transform/operations.
 */
static UrsatzStatus transform_motive(const ApiTransform *transform, unsigned long seed, const char *id, Motive *motive, cJSON *echo_motives,
                                       UrsatzError *error) {
    if (!transform->given) {
        return URSATZ_OK;
    }
    cJSON *entry = cJSON_CreateObject();
    cJSON *chain = NULL;
    const char *derivation = "";
    cJSON *record_json = NULL;
    if (!entry) {
        return api_fail_alloc(error);
    }
    if (transform->has_chain) {
        Motive moved;
        VariantRecord record;
        VariantResult result = variant_apply_chain(motive, &transform->chain, seed, &moved, &record);
        if (result != VARIANT_OK) {
            cJSON_Delete(entry);
            return api_fail(error, URSATZ_ERR_REQUEST, "/transform/operations", "%s refuses motive '%s': %s",
                            transform->id[0] ? transform->id : "the transform", id, variant_result_name(result));
        }
        *motive = moved;
        char *text = variant_record_to_json(&record);
        record_json = text ? cJSON_Parse(text) : NULL;
        free(text);
        chain = record_json ? cJSON_DetachItemFromObjectCaseSensitive(record_json, "chain") : NULL;
        const cJSON *words = record_json ? cJSON_GetObjectItemCaseSensitive(record_json, "derivation") : NULL;
        derivation = cJSON_IsString(words) ? words->valuestring : "";
    }
    if (transform->register_octaves != 0) {
        for (size_t i = 0; i < motive->note_count; i++) {
            if (motive->notes[i].pitch != MOTIVE_SKETCH_PITCH_UNKNOWN) {
                motive->notes[i].pitch += 12 * transform->register_octaves;
            }
        }
    }
    if (!chain) {
        chain = cJSON_CreateObject();
        if (chain) {
            cJSON_AddItemToObject(chain, "steps", cJSON_CreateArray());
        }
    }
    bool ok = chain && cJSON_AddStringToObject(entry, "id", id) && cJSON_AddItemToObject(entry, "chain", chain) &&
              cJSON_AddStringToObject(entry, "derivation", derivation);
    if (ok) {
        chain = NULL;
        ok = cJSON_AddItemToArray(echo_motives, entry);
        entry = ok ? NULL : entry;
    }
    cJSON_Delete(chain);
    cJSON_Delete(entry);
    cJSON_Delete(record_json);
    return ok ? URSATZ_OK : api_fail_alloc(error);
}

/* Fills the motives of the material once the key and the meter are known (the style has given the mode). */
static UrsatzStatus load_material(GrowMaterial *material, const ThemeRequest *theme, const cJSON *request,
                                    const GrowSetup *setup, cJSON *echo_motives, UrsatzError *error) {
    char what[96];
    char path[48];
    UrsatzStatus status;
    for (int s = 0; s < GROW_SLOT_COUNT; s++) {
        if (!theme->slot_motive[s]) {
            continue;
        }
        snprintf(what, sizeof(what), "motive '%s'", theme->slot_motive_id[s]);
        motive_path(path, sizeof path, theme->slot_motive_index[s]);
        Motive *target = s == GROW_SLOT_BASIC ? &material->basic : &material->slot_motives[s];
        status = api_read_degrees_motive(setup->knowledge, what, path, theme->slot_motive[s], NULL, &setup->meter, &setup->key, target, error);
        if (status != URSATZ_OK) {
            return status;
        }
        if (target->accompaniment) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "%s is of the accompaniment role; a slot takes a melodic motive",
                            what);
        }
        status = transform_motive(&theme->transform, setup->seed, theme->slot_motive_id[s], target, echo_motives, error);
        if (status != URSATZ_OK) {
            return status;
        }
        material->has_slot[s] = s != GROW_SLOT_BASIC;
    }
    for (int idea = GROW_IDEA_BASIC + 1; idea < GROW_IDEA_COUNT; idea++) {
        if (!theme->idea_motive[idea]) {
            continue;
        }
        motive_path(path, sizeof path, theme->idea_motive_index[idea]);
        if (!grow_idea_in_pairing(&setup->pairing, (GrowIdea)idea)) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "idea '%s' is not in this theme; the pairing has no %s",
                            grow_idea_name((GrowIdea)idea), grow_idea_name((GrowIdea)idea));
        }
        snprintf(what, sizeof(what), "motive '%s'", theme->idea_motive_id[idea]);
        status = api_read_degrees_motive(setup->knowledge, what, path, theme->idea_motive[idea], NULL, &setup->meter, &setup->key,
                                         &material->idea_motives[idea], error);
        if (status != URSATZ_OK) {
            return status;
        }
        if (material->idea_motives[idea].accompaniment) {
            return api_fail(error, URSATZ_ERR_REQUEST, path, "%s is of the accompaniment role; an idea takes a melodic motive",
                            what);
        }
        status = transform_motive(&theme->transform, setup->seed, theme->idea_motive_id[idea], &material->idea_motives[idea], echo_motives, error);
        if (status != URSATZ_OK) {
            return status;
        }
        material->has_idea[idea] = true;
    }
    if (theme->accompaniment_motive) {
        status = api_read_degrees_motive(setup->knowledge, "the accompaniment motive", "/accompaniment/motive", theme->accompaniment_motive,
                                         "accompaniment", &setup->meter, &setup->key, &material->accompaniment_motive, error);
        if (status != URSATZ_OK) {
            return status;
        }
        material->has_accompaniment_motive = true;
    }
    status = refuse_idea_beside_part(material, theme, setup, error);
    if (status != URSATZ_OK) {
        return status;
    }
    ComposerChords tones;
    const ComposerChords *chords = composer_chords_init(&tones, setup->knowledge, NULL, 0) ? &tones : NULL;
    if (setup->blueprint) {
        return api_blueprint_chords(chords, setup->blueprint, &setup->meter, &setup->key, setup->bars, material->chords, material->chord_numerals,
                                    GROW_EXT_CHORDS, &material->chord_count, error);
    }
    return request_read_chords(chords, cJSON_GetObjectItemCaseSensitive(request, "chords"), "/chords", "the theme", 0, &setup->meter, &setup->key,
                               (long)setup->bars, material->chords, material->chord_numerals, GROW_REQUEST_CHORDS, &material->chord_count,
                               error);
}

/* --- the brief ---------------------------------------------------------------------------------------- */

#define WITHOUT_MAX 8

typedef struct {
    GrowBriefText text;
    char bars_text[16];
    const char *blend;
    const char *blend_weight;
    const char *blend_weights;
    const char *style;
    const char *without[WITHOUT_MAX];
    const char *voicing_id; /* "accompaniment": {"voicing": ...}, resolved in the snapshot by theme_prepare */
    const char *preset;     /* the preset the request names (R-754), NULL for none */
    char preset_pattern[64]; /* its accompaniment pattern, "" for none: the pattern when the request and its blueprint give none */
} ThemeBrief;

/* The members of the brief as the text the options of grow take. */
static UrsatzStatus read_brief(ThemeRequest *theme, const cJSON *request, ThemeBrief *brief, UrsatzError *error) {
    const char *into;
    const char *hybrid;
    const char *key;
    const char *material;
    const char *material_member;
    const char *meter;
    const char *cadence;
    const char *first_cadence;
    const char *voicing;
    const char *style;
    const char *weight;
    const char *development;
    if (!api_request_string(request, "", "into", true, &into, error) ||
        !api_request_string(request, "", "development", false, &development, error) ||
        !api_request_string(request, "", "hybrid", false, &hybrid, error) ||
        !api_request_string(request, "", "key", true, &key, error) || !api_read_material(request, "", true, &material, &material_member, error) ||
        !api_request_string(request, "", "meter", true, &meter, error) ||
        !api_request_string(request, "", "cadence", false, &cadence, error) ||
        !api_request_string(request, "", "first_cadence", false, &first_cadence, error) ||
        !api_request_string(request, "", "voicing", false, &voicing, error) ||
        !api_request_string(request, "", "style", false, &style, error) ||
        !api_request_string(request, "", "style_weight", false, &weight, error) ||
        !api_request_string(request, "", "blend", false, &brief->blend, error) ||
        !api_request_string(request, "", "blend_weight", false, &brief->blend_weight, error) ||
        !api_request_string(request, "", "blend_weights", false, &brief->blend_weights, error)) {
        return URSATZ_ERR_REQUEST;
    }
    GrowBriefText *text = &brief->text;
    text->into = into;
    text->hybrid = hybrid;
    text->key = key;
    text->material = material;
    text->material_member = material_member;
    text->meter = meter;
    text->cadence = cadence;
    text->first_cadence = first_cadence;
    text->development = development;
    text->style_weight = style ? weight : NULL; /* read only with a style */
    text->has_style = style != NULL;
    brief->style = style;
    const cJSON *bars = cJSON_GetObjectItemCaseSensitive(request, "bars");
    if (bars && !cJSON_IsNull(bars)) {
        if (!cJSON_IsNumber(bars)) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/bars", "\"bars\" in the request must be a whole number from 3 to 16");
        }
        snprintf(brief->bars_text, sizeof(brief->bars_text), "%g", bars->valuedouble);
        text->bars = brief->bars_text;
    }
    /* A blueprint gives the accompaniment in its own member (R-743), read as the request's is, without a motive. */
    const cJSON *blueprint = cJSON_GetObjectItemCaseSensitive(request, "blueprint");
    bool in_blueprint = cJSON_IsObject(blueprint);
    const char *base = in_blueprint ? "/blueprint/accompaniment" : "/accompaniment";
    const cJSON *accompaniment = cJSON_GetObjectItemCaseSensitive(in_blueprint ? blueprint : request, "accompaniment");
    if (accompaniment && !cJSON_IsNull(accompaniment)) {
        const char *pattern;
        char path[64];
        if (!cJSON_IsObject(accompaniment)) {
            return api_fail(error, URSATZ_ERR_REQUEST, base, "\"accompaniment\" must be null or {\"pattern\": ...}");
        }
        if (!api_request_string(accompaniment, base, "pattern", true, &pattern, error)) {
            return URSATZ_ERR_REQUEST;
        }
        if (strcmp(pattern, "motive") == 0) {
            snprintf(path, sizeof path, "%s/motive", base);
            if (in_blueprint) {
                return api_fail(error, URSATZ_ERR_REQUEST, path,
                                "a blueprint's accompaniment is a pattern (block, arpeggiated, alberti, oom-pah or a K11 id), not a motive");
            }
            theme->accompaniment_motive = cJSON_GetObjectItemCaseSensitive(accompaniment, "motive");
            if (!cJSON_IsObject(theme->accompaniment_motive)) {
                return api_fail(error, URSATZ_ERR_REQUEST, path, "an accompaniment of pattern \"motive\" needs a \"motive\" member");
            }
            text->accompaniment_motive = true;
        }
        text->accompaniment = pattern;
        const cJSON *voicing_item = cJSON_GetObjectItemCaseSensitive(accompaniment, "voicing");
        if (voicing_item && !cJSON_IsNull(voicing_item)) {
            snprintf(path, sizeof path, "%s/voicing", base);
            if (!cJSON_IsString(voicing_item)) {
                return api_fail(error, URSATZ_ERR_REQUEST, path, "\"voicing\" must be the id of a voicing");
            }
            if (strcmp(pattern, "block") != 0) {
                return api_fail(error, URSATZ_ERR_REQUEST, path, "a voicing needs the accompaniment pattern \"block\", not '%s'",
                                pattern);
            }
            brief->voicing_id = voicing_item->valuestring;
        }
    }
    if (voicing) {
        if (strcmp(voicing, "satb") == 0) {
            text->voicing = true;
        } else if (strcmp(voicing, "chorale") == 0) {
            text->texture = "chorale";
        } else {
            return api_fail(error, URSATZ_ERR_REQUEST, "/voicing", "\"voicing\" in the request must be satb or chorale, not '%s'",
                            voicing);
        }
    }
    if (!text->accompaniment && !text->voicing && !text->texture && brief->preset_pattern[0]) {
        text->accompaniment = brief->preset_pattern;
    }
    const cJSON *without = cJSON_GetObjectItemCaseSensitive(request, "without");
    if (without && !cJSON_IsNull(without) && !(cJSON_IsArray(without) && cJSON_GetArraySize(without) == 0)) {
        if (!style) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/without", "\"without\" in the request needs a \"style\"");
        }
        if (!cJSON_IsArray(without)) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/without", "\"without\" in the request must be a list of categories");
        }
        const cJSON *category = NULL;
        cJSON_ArrayForEach(category, without) {
            if (!cJSON_IsString(category)) {
                return api_fail(error, URSATZ_ERR_REQUEST, "/without", "\"without\" in the request must be a list of categories");
            }
            bool known = false;
            for (size_t i = 0; i < text->without_count; i++) {
                known = known || strcmp(brief->without[i], category->valuestring) == 0;
            }
            if (known) {
                continue;
            }
            if (text->without_count >= WITHOUT_MAX) {
                return api_fail(error, URSATZ_ERR_REQUEST, "/without", "\"without\" names at most %d style categories",
                                WITHOUT_MAX);
            }
            brief->without[text->without_count++] = category->valuestring;
        }
    }
    return URSATZ_OK;
}

/* --- the outputs --------------------------------------------------------------------------------------- */

/* Adds, for each theme of the document, its plan (with "plans") and its explanation (with "explain"). */
static UrsatzStatus add_theme_members(const KnowledgeSnapshot *knowledge, cJSON *document, const GrowRun *run, const char *setup_development,
                                        const ApiOutputOptions *outputs, UrsatzError *error) {
    cJSON *themes = cJSON_GetObjectItemCaseSensitive(document, "themes");
    for (size_t k = 0; k < run->made; k++) {
        cJSON *item = cJSON_GetArrayItem(themes, (int)k);
        const GrowTheme *theme = &run->themes[k];
        if (outputs->plans) {
            PlanJsonError detail;
            PlanProducer producer = composer_plan_producer(knowledge);
            char *text = plan_to_json(theme->plan, &producer, &detail);
            cJSON *plan = text ? cJSON_Parse(text) : NULL;
            free(text);
            if (!plan || !cJSON_AddItemToObject(item, "plan", plan)) {
                cJSON_Delete(plan);
                return api_fail_alloc(error);
            }
        }
        if (outputs->explain) {
            Explanation explanation;
            ExplainResult built = explain_build_grow(theme->plan, api_find_node(theme->plan, "theme"), &theme->outcome,
                                                     theme->checked ? &theme->check : NULL, run->passed, theme->passed_before,
                                                     &explanation);
            char *text = NULL;
            if (built == EXPLAIN_OK) {
                snprintf(explanation.sections[0].development, sizeof(explanation.sections[0].development), "%s",
                         setup_development);
                text = outputs->explain == 2 ? explain_to_json(&explanation) : explain_to_text(&explanation);
                explain_destroy(&explanation);
            }
            if (!text || !cJSON_AddStringToObject(item, "explanation", text)) {
                free(text);
                return api_fail_alloc(error);
            }
            free(text);
        }
    }
    return URSATZ_OK;
}

/* The plan, the MIDI file and the MusicXML of the first theme. */
static UrsatzStatus render_first(const KnowledgeSnapshot *knowledge, const GrowTheme *theme, const ApiOutputOptions *outputs, cJSON *document,
                                   ComposerResponse *out) {
    PlanJsonError json_error;
    PlanProducer producer = composer_plan_producer(knowledge);
    out->plan_json = plan_to_json(theme->plan, &producer, &json_error);
    if (!out->plan_json) {
        return api_fail(&out->error, URSATZ_ERR_INTERNAL, "", "cannot write the plan: %s", json_error.message);
    }
    if (outputs->layers) {
        UrsatzStatus layered = api_layers_json(knowledge, theme->plan, &outputs->export_options, document, &out->error);
        if (layered != URSATZ_OK) {
            return layered;
        }
    }
    if (!outputs->midi && !outputs->musicxml) {
        return URSATZ_OK;
    }
    RenderedPlan rendered;
    PlanExportError detail;
    if (plan_export_render(theme->plan, &rendered, &detail) != PLAN_EXPORT_OK) {
        return api_fail(&out->error, URSATZ_ERR_REQUEST, outputs->midi ? "/midi" : "/musicxml", "cannot render the plan");
    }
    UrsatzStatus status = URSATZ_OK;
    if (outputs->midi &&
        rendered_plan_midi_bytes(knowledge, &rendered, &outputs->export_options, &out->midi, &out->midi_size, &detail) != PLAN_EXPORT_OK) {
        status = api_fail(&out->error, URSATZ_ERR_REQUEST, "/midi", "cannot write the MIDI file: %s", detail.message);
    }
    if (status == URSATZ_OK && outputs->musicxml &&
        rendered_plan_musicxml_text(knowledge, &rendered, &outputs->export_options, &out->musicxml, &detail) != PLAN_EXPORT_OK) {
        status = api_fail(&out->error, URSATZ_ERR_REQUEST, "/musicxml", "cannot write the MusicXML: %s", detail.message);
    }
    rendered_plan_destroy(&rendered);
    return status;
}

/* --- the entry ------------------------------------------------------------------------------------------ */

typedef struct {
    cJSON *request;
    ThemeRequest theme;
    ThemeBrief brief;
    GrowMaterial *material;
    GrowSetup setup;
    ComposerPreferences preferences; /* what the request's "preferences" member gave; the setup points into it */
    bool has_preferences;
    ComposerStyle *style;
    GrowRun run;
    bool ran;
    bool implicit_blueprint;  /* the request named no development and is written as a blueprint (R-756): a theme that cannot be, is balanced */
    GrowBlueprint *blueprint; /* the request's blueprint, NULL for none */
    cJSON *transform_echo;    /* the response's "transform" (R-809), NULL for a request without one */
    PlanScoring scoring;      /* the request's "arrangement" (R-819), set on each made theme's plan */
    bool has_scoring;
    PlanKeyboard keyboard;    /* the request's "keyboard" (R-833), set on each made theme's plan */
    bool has_keyboard;
    LinesRequest lines;       /* the request's "lines" (R-818), written on each made theme's plan */
    bool has_lines;
} ThemeState;

/*
 * Whether the request fits the generated blueprint (R-752): an 8-bar sentence or period in 4/4, 3/4 or 6/8, in a major or natural minor key,
 * from a full basic motif of at most 2 bars, with nothing beside it that gives chords, ideas, a style or a voicing. NULL when it fits, else
 * the reason.
 */
static const char *generate_refusal(const ThemeState *state) {
    const GrowSetup *setup = &state->setup;
    static const char *const GIVEN[] = {"construction", "blueprint", "chords", "ideas"};
    static const char *const WHAT[] = {"the request gives a construction", "the request gives a blueprint", "the request gives chords",
                                       "the request gives idea motives"};
    static char reason[96];
    Rational bar;
    if (setup->bars != 8) {
        snprintf(reason, sizeof reason, "the theme has %zu bars", setup->bars);
        return reason;
    }
    if (setup->into == GROW_INTO_HYBRID) {
        return "the theme is a hybrid";
    }
    for (size_t i = 0; i < sizeof(GIVEN) / sizeof(GIVEN[0]); i++) {
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(state->request, GIVEN[i]);
        if (item && !cJSON_IsNull(item)) {
            return WHAT[i];
        }
    }
    if (state->brief.style != NULL) {
        return "the request gives a style";
    }
    if (state->brief.voicing_id != NULL || setup->has_voicing) {
        return "the request gives a voicing";
    }
    for (int slot = 0; slot < GROW_SLOT_COUNT; slot++) {
        if (slot != GROW_SLOT_BASIC && state->theme.slot_motive[slot]) {
            return "the request gives a slot besides basic";
        }
    }
    if (!state->theme.slot_motive[GROW_SLOT_BASIC] || setup->motive == NULL || setup->motive->form != MOTIVE_SKETCH_FORM_FULL) {
        return "the basic motif is not a full motive";
    }
    if (plan_meter_bar_length(&setup->meter, &bar) != PLAN_OK ||
        rational_cmp(setup->motive->length, (Rational){bar.num * 2, bar.den}) > 0) {
        return "the basic motif is longer than 2 bars";
    }
    const char *material = setup->key.material ? setup->key.material->id : "";
    if (strcmp(material, "omt.material.major") != 0 && strcmp(material, "omt.material.natural-minor") != 0) {
        return "the key is not major or natural minor";
    }
    bool meter = setup->meter.beats_per_bar == 4 && setup->meter.beat_unit == 4;
    meter = meter || (setup->meter.beats_per_bar == 3 && setup->meter.beat_unit == 4);
    meter = meter || (setup->meter.beats_per_bar == 6 && setup->meter.beat_unit == 8);
    return meter ? NULL : "the meter is not 4/4, 3/4 or 6/8";
}

/* A blueprint gives its chords, its accompaniment and its idea motives per bar: the request's own members are refused beside it. */
static UrsatzStatus refuse_beside_blueprint(const cJSON *request, UrsatzError *error) {
    static const struct {
        const char *member;
        const char *what;
    } BESIDE[] = {{"chords", "chords"}, {"accompaniment", "accompaniment"}, {"ideas", "idea motives"}};
    for (size_t i = 0; i < sizeof(BESIDE) / sizeof(BESIDE[0]); i++) {
        const cJSON *item = cJSON_GetObjectItemCaseSensitive(request, BESIDE[i].member);
        if (item && !cJSON_IsNull(item)) {
            char path[32];
            snprintf(path, sizeof path, "/%s", BESIDE[i].member);
            return api_fail(error, URSATZ_ERR_REQUEST, path, "a blueprint gives its %s per bar: leave \"%s\" out", BESIDE[i].what,
                            BESIDE[i].member);
        }
    }
    return URSATZ_OK;
}

/* Reads the blueprint once the meter, the bars and the pairing are known, and checks it against the ideas of the form. */
static UrsatzStatus read_blueprint(ThemeState *state, const cJSON *blueprint, UrsatzError *error) {
    GrowSetup *setup = &state->setup;
    state->blueprint = calloc(1, sizeof(*state->blueprint));
    if (!state->blueprint) {
        return api_fail_alloc(error);
    }
    UrsatzStatus status = grow_blueprint_read(blueprint, setup->knowledge, &setup->meter, setup->bars, state->blueprint, error);
    if (status != URSATZ_OK) {
        return status;
    }
    SectionConstruction chosen;
    const SectionConstruction *construction = setup->has_construction ? &setup->construction : NULL;
    if (!construction && setup->bars != 4 && setup->bars != 8) {
        /* The construction the length makes (R-469): the basic motif is not known before the plan is built. */
        if (!grow_construction_choose(NULL, &setup->meter, setup->bars, &setup->pairing, setup->cadence, &chosen)) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/bars", "no construction makes a %zu-bar theme of this pairing", setup->bars);
        }
        setup->has_construction = true;
        setup->construction = chosen;
        construction = &setup->construction;
    }
    setup->blueprint = state->blueprint;
    const cJSON *slots = cJSON_GetObjectItemCaseSensitive(state->request, "slots");
    const cJSON *basic = cJSON_IsObject(slots) ? cJSON_GetObjectItemCaseSensitive(slots, "basic") : NULL;
    return grow_blueprint_check_ideas(state->blueprint, &setup->pairing, &setup->meter, setup->bars, construction,
                                      basic && !cJSON_IsNull(basic), error);
}

/* The response's "transform": the preset's id, the motives it was applied to (filled as they are read), and what it set. */
static cJSON *make_transform_echo(const ApiTransform *transform, const cJSON *request) {
    cJSON *echo = cJSON_CreateObject();
    const cJSON *blueprint = cJSON_GetObjectItemCaseSensitive(request, "blueprint");
    const cJSON *holder = cJSON_IsObject(blueprint) ? blueprint : request;
    const cJSON *accompaniment = transform->has_accompaniment ? cJSON_GetObjectItemCaseSensitive(holder, "accompaniment") : NULL;
    bool ok = echo && (transform->id[0] ? cJSON_AddStringToObject(echo, "id", transform->id) != NULL : cJSON_AddNullToObject(echo, "id") != NULL) &&
              cJSON_AddArrayToObject(echo, "motives") &&
              (transform->has_mode ? cJSON_AddStringToObject(echo, "material", transform->mode) != NULL
                                   : cJSON_AddNullToObject(echo, "material") != NULL) &&
              (transform->has_tempo ? cJSON_AddNumberToObject(echo, "tempo", (double)transform->tempo) != NULL
                                    : cJSON_AddNullToObject(echo, "tempo") != NULL) &&
              cJSON_AddNumberToObject(echo, "register", transform->register_octaves) &&
              (accompaniment ? cJSON_AddItemToObject(echo, "accompaniment", cJSON_Duplicate(accompaniment, true))
                             : cJSON_AddNullToObject(echo, "accompaniment") != NULL);
    if (!ok) {
        cJSON_Delete(echo);
        return NULL;
    }
    return echo;
}

static UrsatzStatus theme_prepare(ThemeState *state, const UrsatzJob *job, ApiOutputOptions *outputs, UrsatzError *error) {
    const cJSON *request = state->request;
    const char *schema;
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(request, "schema_version");
    if (!api_request_string(request, "", "schema", true, &schema, error)) {
        return URSATZ_ERR_REQUEST;
    }
    if (strcmp(schema, SCHEMA_NAME) != 0) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/schema", "the request must have \"schema\": \"%s\"", SCHEMA_NAME);
    }
    if (!cJSON_IsNumber(version) || version->valuedouble != 2) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/schema_version",
                        "the request must have \"schema_version\": 2 (see docs/theme-request.md)");
    }
    UrsatzStatus status = api_theme_transform(state->request, state->setup.knowledge, &state->theme.transform, error);
    if (status != URSATZ_OK) {
        return status;
    }
    if (state->theme.transform.given && !(state->transform_echo = make_transform_echo(&state->theme.transform, request))) {
        return api_fail_alloc(error);
    }
    const cJSON *blueprint = cJSON_GetObjectItemCaseSensitive(request, "blueprint");
    blueprint = blueprint && !cJSON_IsNull(blueprint) ? blueprint : NULL;
    status = blueprint ? refuse_beside_blueprint(request, error) : URSATZ_OK;
    if (status == URSATZ_OK && !api_read_preset_name(request, &state->brief.preset, error)) {
        status = URSATZ_ERR_REQUEST;
    }
    if (status == URSATZ_OK && state->brief.preset) {
        /* The preset's accompaniment is the pattern when the request gives none: read before the brief. */
        ComposerPreferences scratch;
        char message[COMPOSER_PREFERENCES_MESSAGE_MAX];
        composer_preferences_default(&scratch);
        if (!composer_preset_apply(state->brief.preset, &scratch, state->brief.preset_pattern, sizeof state->brief.preset_pattern, message,
                                   sizeof message)) {
            status = api_fail(error, URSATZ_ERR_INTERNAL, "/preset", "%s", message);
        }
    }
    if (status == URSATZ_OK) {
        status = read_motives(&state->theme, request, blueprint != NULL, error);
    }
    if (status == URSATZ_OK) {
        status = read_brief(&state->theme, request, &state->brief, error);
    }
    if (status == URSATZ_OK && state->brief.voicing_id != NULL) {
        state->setup.block_voicing = knowledge_snapshot_voicing(state->setup.knowledge, state->brief.voicing_id);
        if (state->setup.block_voicing == NULL) {
            status = api_fail(error, URSATZ_ERR_REQUEST, blueprint ? "/blueprint/accompaniment/voicing" : "/accompaniment/voicing",
                              "'%s' is not a voicing; see the vocabulary's voicings", state->brief.voicing_id);
        }
    }
    if (status == URSATZ_OK) {
        status = api_read_output_options(request, outputs, error);
    }
    if (status != URSATZ_OK) {
        return status;
    }

    GrowSetup *setup = &state->setup;
    bool present;
    bool check = false;
    unsigned long seed = 0;
    unsigned long suggest = 1;
    if (!api_member_bool(request, "check", &check, &present, error) ||
        !api_member_whole(request, "seed", 0, GROW_SEED_MAX, &seed, &present, error)) {
        return URSATZ_ERR_REQUEST;
    }
    setup->seed = present ? seed : api_default_seed();
    if (!api_member_whole(request, "suggest", 1, GROW_MAX_SUGGESTIONS, &suggest, &present, error)) {
        return URSATZ_ERR_REQUEST;
    }
    setup->suggest = suggest;
    setup->suggested = present;
    setup->check = check;
    setup->explain = outputs->explain != 0;
    setup->job = job;

    /*
     * The settings of the melody, of the development's fidelity minimums and continuation, and of its contrasting ideas.
     * The motif group shapes a theme's drawn rhythms and its new material (R-475, R-477) and nothing else: a theme's
     * motives come from the request (docs/theme-request.md).
     */
    if (!api_read_preferences_with_preset(request, &state->preferences, &state->has_preferences, NULL, 0, error)) {
        return URSATZ_ERR_REQUEST;
    }
    setup->preset = state->brief.preset;
    if (state->has_preferences) {
        setup->melody = &state->preferences.melody;
        setup->voicing_waive = state->preferences.texture.waive;
        setup->fidelity = &state->preferences.development;
        setup->continuation = &state->preferences.continuation;
        setup->basic_as_written = state->preferences.basic_as_written;
        setup->contrast = &state->preferences.contrast;
        setup->functions = &state->preferences.functions;
        setup->critic = &state->preferences.critic;
        setup->mixture = &state->preferences.harmony.mixture;
        setup->color = &state->preferences.harmony.color;
        setup->motif = &state->preferences.motif;
        setup->blueprint_preferences = &state->preferences.blueprint;
    }

    status = api_grow_read_brief(&state->brief.text, setup, error);
    if (status != URSATZ_OK && blueprint && strncmp(error->path, "/accompaniment", 14) == 0) {
        /* The accompaniment was the blueprint's. */
        char path[sizeof error->path];
        snprintf(path, sizeof path, "/blueprint%.100s", error->path);
        snprintf(error->path, sizeof error->path, "%s", path);
    }
    if (status == URSATZ_OK) {
        status = api_grow_read_construction(request, setup, error);
    }
    if (status == URSATZ_OK && blueprint) {
        status = read_blueprint(state, blueprint, error);
    }
    if (status != URSATZ_OK) {
        return status;
    }
    ComposerStyleWeights weights;
    memset(&weights, 0, sizeof(weights));
    status = api_read_blend(state->brief.style != NULL, state->brief.blend, state->brief.blend_weight,
                            state->brief.blend_weights, &weights, error);
    if (status != URSATZ_OK) {
        return status;
    }
    /* The tempo of the request wins over the style's, and is the tempo of the files. */
    PlanExportOptions tempo_options = plan_export_options_default();
    status = api_read_tempo(request, &tempo_options, error);
    if (status != URSATZ_OK) {
        return status;
    }
    bool has_tempo = cJSON_GetObjectItemCaseSensitive(request, "tempo") && !cJSON_IsNull(cJSON_GetObjectItemCaseSensitive(request, "tempo"));
    if (has_tempo) {
        outputs->export_options.tempo_numerator = tempo_options.tempo_numerator;
        outputs->export_options.tempo_denominator = tempo_options.tempo_denominator;
    }
    status = api_read_arrangement(request, setup->knowledge, &state->scoring, &state->has_scoring, error);
    if (status != URSATZ_OK) {
        return status;
    }
    status = api_read_keyboard(request, &state->keyboard, &state->has_keyboard, error);
    if (status != URSATZ_OK) {
        return status;
    }
    {
        const cJSON *meter_member = cJSON_GetObjectItemCaseSensitive(request, "meter");
        status = api_read_lines(request, setup->knowledge, cJSON_IsString(meter_member) ? meter_member->valuestring : "4/4", &state->lines,
                                &state->has_lines, error);
        if (status != URSATZ_OK) {
            return status;
        }
        if (state->has_lines && state->lines.layer_count > 0 && (state->brief.voicing_id != NULL || setup->has_voicing)) {
            return api_fail(error, URSATZ_ERR_REQUEST, "/lines/layers", "layers replace the accompaniment; voicing writes a chorale");
        }
    }
    if (state->brief.style) {
        status = api_load_blend(state->brief.style, state->brief.blend, &weights, state->brief.without,
                                state->brief.text.without_count, &state->style, error);
        if (status != URSATZ_OK) {
            return status;
        }
    }
    setup->style = state->style;
    setup->without = state->brief.without;
    setup->without_count = state->brief.text.without_count;
    Rational option_tempo = {outputs->export_options.tempo_numerator, outputs->export_options.tempo_denominator};
    status = api_grow_set_tempo_and_mode(setup, has_tempo ? &option_tempo : NULL, error);
    if (status != URSATZ_OK) {
        return status;
    }
    if (!has_tempo && setup->tempo.den > 0) {
        outputs->export_options.tempo_numerator = setup->tempo.num;
        outputs->export_options.tempo_denominator = setup->tempo.den;
    }

    state->material = calloc(1, sizeof(*state->material));
    if (!state->material) {
        return api_fail_alloc(error);
    }
    status = load_material(state->material, &state->theme, request, setup,
                           state->transform_echo ? cJSON_GetObjectItemCaseSensitive(state->transform_echo, "motives") : NULL, error);
    if (status != URSATZ_OK) {
        return status;
    }
    setup->motive = &state->material->basic;
    setup->accompaniment_motive = state->material->has_accompaniment_motive ? &state->material->accompaniment_motive : NULL;
    setup->material = state->material;
    /* A request that names no development is written as a blueprint when it can be (R-756); one that cannot keeps the balanced development. */
    if (!state->brief.text.development && !setup->generate_blueprint) {
        setup->generate_blueprint = generate_refusal(state) == NULL;
        state->implicit_blueprint = setup->generate_blueprint;
    }
    if (setup->generate_blueprint) {
        /* A generated blueprint's candidates are ranked by the critic (R-755): the request's critic settings, or the defaults. */
        setup->critic = &state->preferences.critic;
    }
    const char *refusal = setup->generate_blueprint && state->brief.text.development ? generate_refusal(state) : NULL;
    if (refusal) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/development",
                        "development blueprint writes an 8-bar sentence or period from a motif of up to 2 bars in a major or minor key in 4/4, 3/4 or 6/8: %s",
                        refusal);
    }
    return URSATZ_OK;
}

/* The response's "lines": one report a theme, {"harmony": {notes, thirds, sixths, held, chord, rests}} for each line the request asked for. */
static cJSON *lines_reports_json(const LinesReport *reports, size_t count) {
    cJSON *array = cJSON_CreateArray();
    for (size_t t = 0; array && t < count; t++) {
        cJSON *item = cJSON_CreateObject();
        bool ok = item != NULL;
        if (ok && reports[t].has_harmony) {
            const LinesHarmonyReport *h = &reports[t].harmony;
            cJSON *harmony = cJSON_CreateObject();
            ok = harmony && cJSON_AddNumberToObject(harmony, "notes", (double)h->notes) && cJSON_AddNumberToObject(harmony, "thirds", (double)h->thirds) &&
                 cJSON_AddNumberToObject(harmony, "sixths", (double)h->sixths) && cJSON_AddNumberToObject(harmony, "held", (double)h->held) &&
                 cJSON_AddNumberToObject(harmony, "chord", (double)h->chord) && cJSON_AddNumberToObject(harmony, "rests", (double)h->rests) &&
                 cJSON_AddItemToObject(item, "harmony", harmony);
            if (!ok) {
                cJSON_Delete(harmony);
            }
        }
        if (ok && reports[t].has_counter) {
            const LinesCounterReport *c = &reports[t].counter;
            cJSON *counter = cJSON_CreateObject();
            ok = counter && cJSON_AddNumberToObject(counter, "onsets", (double)c->onsets) && cJSON_AddNumberToObject(counter, "notes", (double)c->notes) &&
                 cJSON_AddNumberToObject(counter, "rests", (double)c->rests) && cJSON_AddItemToObject(item, "counter_melody", counter);
            if (!ok) {
                cJSON_Delete(counter);
            }
        }
        if (ok && reports[t].layer_count > 0) {
            static const char *const NAMES[] = {"chords", "bass", "arpeggio", "pad"};
            cJSON *layers = cJSON_CreateArray();
            ok = layers && cJSON_AddItemToObject(item, "layers", layers);
            if (!ok) {
                cJSON_Delete(layers);
            }
            for (size_t l = 0; ok && l < reports[t].layer_count; l++) {
                const LinesLayerReport *r = &reports[t].layers[l];
                cJSON *one = cJSON_CreateObject();
                ok = one && cJSON_AddStringToObject(one, "id", r->id) && cJSON_AddStringToObject(one, "layer", NAMES[r->layer]) &&
                     cJSON_AddNumberToObject(one, "spans", (double)r->spans) && cJSON_AddNumberToObject(one, "empty", (double)r->empty) &&
                     cJSON_AddItemToArray(layers, one);
                if (!ok) {
                    cJSON_Delete(one);
                }
            }
        }
        if (ok && reports[t].has_drums) {
            const LinesDrumsReport *d = &reports[t].drums;
            cJSON *drums = cJSON_CreateObject();
            ok = drums && cJSON_AddStringToObject(drums, "groove", d->groove) && cJSON_AddNumberToObject(drums, "bars", (double)d->bars) &&
                 cJSON_AddNumberToObject(drums, "notes", (double)d->notes) && cJSON_AddItemToObject(item, "drums", drums);
            if (!ok) {
                cJSON_Delete(drums);
            }
        }
        if (!ok || !cJSON_AddItemToArray(array, item)) {
            cJSON_Delete(item);
            cJSON_Delete(array);
            return NULL;
        }
    }
    return array;
}

UrsatzStatus composer_api_theme(const ComposerContext *context, const char *request_json,
                                  const UrsatzJob *job, ComposerResponse *out) {
    memset(out, 0, sizeof *out);
    CommonPracticeMaterials materials;
    UrsatzStatus context_status = api_require_knowledge(context, &materials, &out->error);
    if (context_status != URSATZ_OK) {
        return context_status;
    }
    ThemeState state;
    memset(&state, 0, sizeof(state));
    state.setup.knowledge = context->knowledge;
    state.setup.materials = &materials;
    ApiOutputOptions outputs;
    UrsatzStatus status = api_parse_request(request_json, &state.request, &out->error);
    if (status == URSATZ_OK) {
        status = theme_prepare(&state, job, &outputs, &out->error);
    }
    if (status == URSATZ_OK) {
        state.ran = true;
        status = api_grow_run(&state.setup, &state.run, &out->error);
        if (status == URSATZ_ERR_UNSATISFIABLE && state.implicit_blueprint) {
            /* No blueprint could be written and composed for this motif: the request is the balanced theme it was before (R-756). */
            api_grow_run_destroy(&state.run);
            state.setup.generate_blueprint = false;
            state.setup.critic = state.has_preferences ? &state.preferences.critic : NULL;
            status = api_grow_run(&state.setup, &state.run, &out->error);
        }
    }
    LinesReport *line_reports = NULL;
    if (status == URSATZ_OK && state.has_lines) {
        ComposerChords chords;
        line_reports = (LinesReport *)calloc(state.run.made > 0 ? state.run.made : 1, sizeof(LinesReport));
        if (line_reports == NULL || !composer_chords_init(&chords, context->knowledge, NULL, 0)) {
            status = api_fail_alloc(&out->error);
        }
        for (size_t t = 0; status == URSATZ_OK && t < state.run.made; t++) {
            /* the lines are written on each theme's plan after its composition, so the compose run and the critic hear the theme as composed */
            PlanResult written = lines_write(state.run.themes[t].plan, &state.lines, &chords, state.run.themes[t].seed, (Rational){0, 1}, (Rational){0, 1}, &line_reports[t]);
            if (written != PLAN_OK) {
                status = written == PLAN_ERR_ALLOC ? api_fail_alloc(&out->error)
                                                   : api_fail(&out->error, URSATZ_ERR_INTERNAL, "/lines", "cannot write the lines of the theme");
            }
        }
    }
    for (size_t t = 0; status == URSATZ_OK && state.has_scoring && t < state.run.made; t++) {
        /* the arrangement is part of each plan, so its plan file, MIDI and MusicXML are arranged (R-819) */
        if (plan_set_scoring(state.run.themes[t].plan, &state.scoring) != PLAN_OK) {
            status = api_fail_alloc(&out->error);
        }
    }
    for (size_t t = 0; status == URSATZ_OK && state.has_keyboard && t < state.run.made; t++) {
        /* the keyboard choices are part of each plan, so its plan file, MIDI and MusicXML are written as asked (R-832, R-833) */
        if (plan_set_keyboard(state.run.themes[t].plan, &state.keyboard) != PLAN_OK) {
            status = api_fail_alloc(&out->error);
        }
    }
    if (status == URSATZ_OK) {
        GrowThemeInfo info;
        memset(&info, 0, sizeof(info));
        for (int s = 0; s < GROW_SLOT_COUNT; s++) {
            info.slot_motive_id[s] = state.theme.slot_motive_id[s];
        }
        for (int idea = 0; idea < GROW_IDEA_COUNT; idea++) {
            info.idea_motive_id[idea] = state.theme.idea_motive_id[idea];
        }
        const cJSON *chords = cJSON_GetObjectItemCaseSensitive(state.request, "chords");
        info.chords = cJSON_IsArray(chords) ? chords : NULL;
        cJSON *document = api_grow_result_json(&state.setup, &state.run, &info);
        if (document && state.has_lines && !cJSON_AddItemToObject(document, "lines", lines_reports_json(line_reports, state.run.made))) {
            cJSON_Delete(document);
            document = NULL;
        }
        status = document ? add_theme_members(context->knowledge, document, &state.run, api_setup_development_name(&state.setup), &outputs, &out->error) : api_fail_alloc(&out->error);
        if (status == URSATZ_OK && state.has_preferences &&
            !cJSON_AddItemToObject(document, "preferences", composer_preferences_write(&state.preferences))) {
            status = api_fail_alloc(&out->error);
        }
        if (status == URSATZ_OK && state.transform_echo) {
            if (cJSON_AddItemToObject(document, "transform", state.transform_echo)) {
                state.transform_echo = NULL;
            } else {
                status = api_fail_alloc(&out->error);
            }
        }
        if (status == URSATZ_OK && state.has_keyboard) {
            status = api_add_playability(document, state.run.themes[0].plan, context->knowledge, &out->error);
        }
        if (status == URSATZ_OK) {
            status = render_first(context->knowledge, &state.run.themes[0], &outputs, document, out);
        }
        if (status == URSATZ_OK) {
            status = api_respond_json(out, document);
        } else {
            cJSON_Delete(document);
        }
    }
    if (state.ran) {
        api_grow_run_destroy(&state.run);
    }
    free(line_reports);
    free(state.material);
    free(state.blueprint);
    composer_style_destroy(state.style);
    cJSON_Delete(state.transform_echo);
    cJSON_Delete(state.request);
    if (status != URSATZ_OK) {
        UrsatzError error = out->error;
        composer_response_destroy(out);
        out->error = error;
    }
    return status;
}

UrsatzStatus api_theme_validate(const KnowledgeSnapshot *knowledge, const CommonPracticeMaterials *materials, const cJSON *request,
                                  UrsatzError *error) {
    ThemeState state;
    memset(&state, 0, sizeof(state));
    state.setup.knowledge = knowledge;
    state.setup.materials = materials;
    ApiOutputOptions outputs;
    memset(&outputs, 0, sizeof(outputs));
    state.request = cJSON_Duplicate(request, true);
    UrsatzStatus status = state.request ? theme_prepare(&state, NULL, &outputs, error) : api_fail_alloc(error);
    if (status == URSATZ_OK) {
        /* Build the plan as Compose would, without seeding: the first refusal is the answer. */
        GrowRequest grow;
        Plan *plan = NULL;
        GrowRefusal refusal;
        api_grow_request_for(&state.setup, state.setup.seed, &grow);
        GrowResult built = grow_build_plan_checked(&grow, &plan, &refusal);
        if (built == GROW_OK) {
            plan_destroy(plan);
        } else if (built == GROW_ERR_ALLOC) {
            status = api_fail_alloc(error);
        } else {
            status = api_fail(error, URSATZ_ERR_UNSATISFIABLE, refusal.path, "%s", refusal.message);
        }
    }
    free(state.material);
    free(state.blueprint);
    composer_style_destroy(state.style);
    cJSON_Delete(state.transform_echo);
    cJSON_Delete(state.request);
    return status;
}
