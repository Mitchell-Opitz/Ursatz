#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <ursatz_composer/composer.h>
#include <ursatz_composer/analyzer_check.h>
#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/compose.h>
#include <ursatz_composer/explain.h>
#include <ursatz_composer/form_figure.h>
#include <ursatz_composer/form_hear.h>
#include <ursatz_composer/form_return.h>
#include <ursatz_composer/export.h>
#include <ursatz_composer/piece_reopen.h>
#include <plan/plan_json.h>
#include <plan/plan_state.h>
#include <ursatz_composer/regenerate.h>
#include <ursatz_composer/render.h>

#include <plan/plan_edit.h>
#include "api_internal.h"
#include "api_piece.h"
#include "api_workflow.h"
#include "grow/grow_internal.h"
#include "structure/plan_util.h"
#include "structure/request_parse.h"
#include "util/util.h"
#include <ursatz_composer/piece_plan_keys.h>

/*
 * The piece entry (docs/api.md): the piece request composed, or its loop plan regenerated in one section, with the ending
 * version built from the loop's. The seeds are tried one after another; the plans, the result document, the MIDI file and the
 * MusicXML of the loop version are made in memory.
 */

UrsatzStatus api_piece_fail_cancelled(UrsatzError *error) {
    return api_fail(error, URSATZ_ERR_CANCELLED, "", "cancelled");
}

/* ------------------------------------------------------------- composing */

size_t api_piece_version_names(const FormSpec *form, const char **names, const char **labels, size_t capacity) {
    size_t count = 0;
    if (form->request_sections && form->loop_role_count > 0) {
        if (count < capacity) {
            names[count] = "loop";
            labels[count++] = "Loop version";
        }
        if (count < capacity) {
            names[count] = "ending";
            labels[count++] = "Ending version";
        }
    } else if (count < capacity) {
        names[count] = "piece";
        labels[count++] = "Piece";
    }
    return count;
}

void api_piece_version_destroy(PieceVersion *version) {
    if (version->composed) {
        compose_outcome_destroy(&version->outcome);
    }
    piece_performance_destroy(&version->performance);
    plan_destroy(version->plan);
    memset(version, 0, sizeof(*version));
}

UrsatzStatus api_piece_refuse_performed(const PieceSpec *request, UrsatzError *error) {
    if (request->form && form_spec_performed(request->form)) {
        return api_fail(error, URSATZ_ERR_REQUEST, "/request/form",
                        "regenerate and variations of the %s form are Later: it is composed whole", request->form->label);
    }
    return URSATZ_OK;
}

const Plan *api_piece_version_output_plan(const PieceVersion *version) {
    return version->performed ? version->performance.plan : version->plan;
}

void api_piece_made_destroy(PieceMade *piece) {
    for (size_t i = 0; i < API_PIECE_VERSIONS_MAX; i++) {
        api_piece_version_destroy(&piece->versions[i]);
    }
    piece_parts_destroy(&piece->parts);
}

/* How many versions the form of the request has, and the name of one in the document: "loop" and "ending", or "piece". */
size_t api_piece_version_count(const PieceSpec *request) {
    const char *names[API_PIECE_VERSIONS_MAX];
    const char *labels[API_PIECE_VERSIONS_MAX];
    return api_piece_version_names(request->form, names, labels, API_PIECE_VERSIONS_MAX);
}

const char *api_piece_version_name(const PieceSpec *request, size_t index) {
    const char *names[API_PIECE_VERSIONS_MAX];
    const char *labels[API_PIECE_VERSIONS_MAX];
    return api_piece_version_names(request->form, names, labels, API_PIECE_VERSIONS_MAX) > index ? names[index] : "";
}

const char *api_piece_first_version_name(const PieceSpec *request) {
    return api_piece_version_name(request, 0);
}

void api_piece_make_config(const PieceSpec *request, bool check, unsigned long seed, ComposeConfig *config) {
    memset(config, 0, sizeof(*config));
    config->seed = seed;
    config->analyzer_check = check;
    config->style = request->style;
    config->style_weight = request->weight;
    config->basic = request->basic;
    config->tempo = request->tempo;
    config->pool = request->pool;
    config->pool_count = request->pool_count;
    config->job = request->job;
    config->knowledge = request->knowledge;
    config->block_voicing = request->request.accompaniment_voicing;
    /* The piece's settings, as a theme's are carried (R-801); the defaults are what a request without them gets. */
    if (request->has_preferences) {
        const ComposerPreferences *preferences = &request->preferences;
        config->melody = &preferences->melody;
        config->voicing_waive = preferences->texture.waive;
        config->fidelity = &preferences->development;
        config->context.continuation = preferences->continuation;
        config->context.basic_as_written = preferences->basic_as_written;
        config->context.contrast = preferences->contrast;
        config->context.functions = preferences->functions;
        config->context.motif = &preferences->motif;
        config->mixture = &preferences->harmony.mixture;
        config->color = &preferences->harmony.color;
    }
}

void api_piece_config_blueprints(const PieceSpec *request, const Plan *plan, GrowSectionBlueprint storage[PIECE_STRUCTURE_MAX_SECTIONS],
                                 ApiPieceSectionSettings *settings, ComposeConfig *config) {
    size_t own = 0;
    for (size_t i = 0; plan && i < request->request.section_count && i < PIECE_STRUCTURE_MAX_SECTIONS; i++) {
        const ComposerPreferences *preferences = request->section_preferences[i];
        NodeId node = plan_section_named(plan, request->sections[i].description.id);
        if (!preferences || node == PLAN_NODE_NONE) {
            continue;
        }
        settings->melody[own].section = node;
        settings->melody[own].params = preferences->melody;
        settings->melody[own].params.sections = NULL;
        settings->melody[own].params.section_count = 0;
        settings->development[own].section = node;
        settings->development[own].continuation = preferences->continuation;
        settings->development[own].basic_as_written = preferences->basic_as_written;
        settings->development[own].contrast = preferences->contrast;
        settings->development[own].functions = preferences->functions;
        settings->development[own].fidelity = preferences->development;
        own++;
    }
    config->melody_sections = own > 0 ? settings->melody : NULL;
    config->melody_section_count = own;
    config->context.section_settings = own > 0 ? settings->development : NULL;
    config->context.section_setting_count = own;
    size_t count = 0;
    for (size_t i = 0; plan && i < request->request.section_count && i < PIECE_STRUCTURE_MAX_SECTIONS; i++) {
        const PieceSection *section = &request->sections[i];
        const struct GrowBlueprint *blueprint = request->connect_blueprint[i] ? request->connect_blueprint[i] : section->blueprint;
        if (!blueprint || (section->fill != PIECE_FILL_BLUEPRINT && !request->connect_blueprint[i])) {
            continue;
        }
        for (NodeId node = 1; node <= plan_node_count(plan); node++) {
            if (plan_has_node(plan, node) && plan_node_kind(plan, node) == PLAN_NODE_SECTION &&
                strcmp(plan_node_name(plan, node), section->description.id) == 0) {
                storage[count].section = node;
                storage[count].blueprint = blueprint;
                count++;
                break;
            }
        }
    }
    config->context.section_blueprints = storage;
    config->context.section_blueprint_count = count;
}

PieceResult api_piece_compose_version(const PieceSpec *request, bool check, unsigned long seed, PieceVersion *version) {
    ComposeConfig config;
    GrowSectionBlueprint blueprints[PIECE_STRUCTURE_MAX_SECTIONS];
    ApiPieceSectionSettings settings;
    api_piece_make_config(request, check, seed, &config);
    api_piece_config_blueprints(request, version->plan, blueprints, &settings, &config);
    PieceResult result = compose_run(version->plan, &config, &version->outcome);
    version->composed = true;
    return result;
}

PieceResult api_piece_compose_ending(const PieceSpec *request, bool check, unsigned long seed, PieceMade *piece) {
    PieceResult result = piece_build_ending(piece->versions[0].plan, &request->request, &piece->versions[1].plan);
    if (result == PIECE_OK) {
        result = api_piece_compose_version(request, check, seed + PIECE_ENDING_SEED_OFFSET, &piece->versions[1]);
    }
    return result;
}

/* The arrangement (R-819) and the keyboard choices (R-833) of the request on one plan. */
static bool set_plan_choices(const PieceSpec *request, Plan *plan) {
    return plan == NULL || ((!request->has_scoring || plan_set_scoring(plan, &request->scoring) == PLAN_OK) &&
                            (!request->has_keyboard || plan_set_keyboard(plan, &request->keyboard) == PLAN_OK));
}

/* The arrangement and the keyboard choices of the request on the plan each version is written out from: the plan file, the MIDI and the MusicXML. */
static PieceResult set_choices(const PieceSpec *request, PieceMade *piece) {
    for (size_t i = 0; i < piece->version_count; i++) {
        PieceVersion *version = &piece->versions[i];
        if (!set_plan_choices(request, version->performed ? version->performance.plan : version->plan)) {
            return PIECE_ERR_ALLOC;
        }
    }
    for (size_t i = 0; i < piece->parts.count; i++) {
        if (!set_plan_choices(request, piece->parts.plans[i])) {
            return PIECE_ERR_ALLOC;
        }
    }
    if (request->has_passes) {
        /* the passes (R-845) resolve against the loop's lines: the loop gets them, the ending version its own from them */
        PlanPasses loop;
        PlanPasses ending;
        PieceResult resolved = api_passes_resolve(&request->passes, request->knowledge, piece->versions[0].plan, &loop, &ending, &piece->passes_refusal);
        if (resolved != PIECE_OK) {
            return resolved;
        }
        if (plan_set_passes(piece->versions[0].plan, &loop) != PLAN_OK ||
            (piece->version_count == 2 && piece->versions[1].plan != NULL && plan_set_passes(piece->versions[1].plan, &ending) != PLAN_OK)) {
            return PIECE_ERR_ALLOC;
        }
    }
    return PIECE_OK;
}

/*
 * One try from a seed: the first version (the loop of a game loop), then the ending version built from it with seed + 20. A
 * sized form has the one version, and its plan is built again with the seed, which plans the keys of a modulating piece.
 */
PieceResult api_piece_compose(PieceSpec *request, bool check, unsigned long seed, PieceMade *piece) {
    memset(piece, 0, sizeof(*piece));
    piece->seed = seed;
    piece->version_count = api_piece_version_count(request);
    request->request.seed = seed; /* a game loop's blueprint sections draw from it (R-799) */
    /*
     * A compound form composes each part as a piece of its own and performs them in order. The version has no plan and no
     * outcome of its own: the rows read the parts (R-485).
     */
    if (!request->form->request_sections && request->form->part_count > 0) {
        PieceVersion *version = &piece->versions[0];
        ComposeConfig config;
        api_piece_make_config(request, check, seed, &config);
        PieceResult composed = piece_compose_parts(request->form, &request->request, &config, &piece->parts);
        for (size_t i = 0; composed == PIECE_OK && request->has_lines && i < piece->parts.count; i++) {
            /* each part's lines, with the part's seed, before the parts are performed in order (R-840) */
            if (piece->parts.plans[i] != NULL) {
                composed = api_piece_write_lines(request, piece->parts.plans[i], seed + PIECE_PART_SEED_STRIDE * i, (Rational){0, 1},
                                                 (Rational){0, 1}, piece->has_lines_report ? NULL : &piece->lines_report);
                piece->has_lines_report = true;
            }
        }
        if (composed == PIECE_OK) {
            version->composed = true;
            version->parts = &piece->parts;
            composed = piece_perform_compound(request->form, request->request.bars, request->request.count, &piece->parts,
                                              &version->performance);
            version->performed = composed == PIECE_OK;
        }
        return composed;
    }
    PieceResult result = piece_build_plan(&request->request, &piece->versions[0].plan);
    if (result == PIECE_OK) {
        result = api_piece_compose_version(request, check, seed, &piece->versions[0]);
    }
    /*
     * The lines of the request (R-840), over the loop before it is performed. A game loop keeps a copy of the loop as composed: its ending
     * is composed from that, so it is the ending a piece without lines has.
     */
    Plan *bare = NULL;
    if (result == PIECE_OK && request->has_lines) {
        if (piece->version_count == 2 && plan_clone(piece->versions[0].plan, &bare) != PLAN_OK) {
            result = PIECE_ERR_ALLOC;
        }
        if (result == PIECE_OK) {
            result = api_piece_write_lines(request, piece->versions[0].plan, seed, (Rational){0, 1}, (Rational){0, 1}, &piece->lines_report);
            piece->has_lines_report = result == PIECE_OK;
        }
    }
    /* A form with repeats is composed once and performed in order; the performance is what is rendered (R-485). */
    if (result == PIECE_OK && !request->form->request_sections && form_spec_performed(request->form)) {
        PieceVersion *version = &piece->versions[0];
        PiecePerformPart part = {request->form, form_spec_size(request->form, request->request.bars, request->request.count),
                                 version->plan, true, NULL};
        result = piece_perform(&part, 1, &version->performance);
        version->performed = result == PIECE_OK;
    }
    if (result == PIECE_OK && piece->version_count == 2 && bare != NULL) {
        result = api_piece_compose_ending_lines(request, check, seed, piece, bare); /* destroys bare */
        bare = NULL;
    } else if (result == PIECE_OK && piece->version_count == 2) {
        result = api_piece_compose_ending(request, check, seed, piece);
    }
    plan_destroy(bare);
    if (result == PIECE_OK && (request->has_scoring || request->has_keyboard || request->has_passes)) {
        result = set_choices(request, piece);
    }
    return result;
}

bool api_piece_cancelled(const PieceMade *piece) {
    for (size_t i = 0; i < piece->parts.count; i++) {
        if (piece->parts.outcomes[i].cancelled) {
            return true;
        }
    }
    for (size_t i = 0; i < piece->version_count; i++) {
        if (piece->versions[i].composed && piece->versions[i].outcome.cancelled) {
            return true;
        }
    }
    return false;
}

