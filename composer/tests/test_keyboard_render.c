#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>
#include <plan/plan_edit.h>
#include <plan/plan_json.h>
#include <plan/plan_lines.h>
#include <realization/movement.h>
#include <realization/performer_part.h>
#include <realization/playability.h>
#include <realization/work.h>
#include <ursatz_composer/composer_api.h>
#include <ursatz_composer/export.h>
#include <ursatz_composer/render.h>

#include "render/movement_build.h"
#include "support/test_composer.h"
#include "support/test_knowledge.h"
#include "support/test_support.h"
#include "ursatz_test.h"

#ifndef COMPOSER_FIXTURE_DIR
#error "COMPOSER_FIXTURE_DIR is not defined"
#endif

/*
 * The sustain pedal and the hands of a rendered piano part (R-832): a theme in block chords and a ternary piece in Alberti bass,
 * composed at seed 1 and rendered with the plan's keyboard choices set here.
 *   - {fit, chords}: the piano part holds one pedal marking per chord of the render, the MIDI has controller 64 at 127 and at 0, the
 *     MusicXML has pedal starts and stops, and the playability check finds nothing;
 *   - {fit, pattern}: the block pattern asks for a pedal on each chord, the Alberti pattern asks for none: the ternary piece has no
 *     marking and no finding;
 *   - {lines, none}: the hands are as the scoring gives them, no pedal, and the Alberti bass reaches over one hand;
 *   - a plan without keyboard choices renders the same bytes as its clone.
 */

static char *compose(const char *fixture, bool piece) {
    char path[512];
    snprintf(path, sizeof(path), "%s/keyboard/%s", COMPOSER_FIXTURE_DIR, fixture);
    char *text = test_must_read_file(path, NULL);
    cJSON *request = cJSON_Parse(text);
    free(text);
    assert(request != NULL);
    if (piece) {
        /* a piece request is wrapped: {"request": <the piece request>, "seed": 1, ...} */
        cJSON *wrapper = cJSON_CreateObject();
        assert(wrapper != NULL && cJSON_AddItemToObject(wrapper, "request", request));
        request = wrapper;
        assert(cJSON_AddNumberToObject(request, "seed", 1) != NULL);
    } else {
        assert(cJSON_AddStringToObject(request, "seed", "1") != NULL);
    }
    assert(cJSON_AddFalseToObject(request, "check") != NULL && cJSON_AddFalseToObject(request, "midi") != NULL);
    assert(cJSON_AddFalseToObject(request, "musicxml") != NULL && cJSON_AddFalseToObject(request, "plain_midi") != NULL);
    char *printed = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    ComposerResponse response;
    UrsatzStatus status = piece ? composer_api_piece(test_context(), printed, NULL, &response)
                                : composer_api_theme(test_context(), printed, NULL, &response);
    if (status != URSATZ_OK) {
        fprintf(stderr, "%s: %s: %s\n", fixture, test_status_name(status), response.error.message);
    }
    assert(status == URSATZ_OK && response.plan_json != NULL);
    char *plan_json = strdup(response.plan_json);
    composer_response_destroy(&response);
    free(printed);
    return plan_json;
}

static Plan *read_plan(const char *json) {
    Plan *plan = NULL;
    PlanJsonError error;
    PlanResult result = plan_from_json(test_knowledge(), json, composer_plan_read_hooks(), &plan, &error);
    if (result != PLAN_OK) {
        fprintf(stderr, "plan: %s\n", error.message);
    }
    assert(result == PLAN_OK);
    return plan;
}

/* Renders the plan for an export with the keyboard choices (none: the plan as it is). */
static void render(Plan *plan, const PlanKeyboard *keyboard, RenderedPlan *rendered) {
    PlanExportError error;
    assert(plan_set_keyboard(plan, keyboard) == PLAN_OK);
    memset(rendered, 0, sizeof(*rendered));
    assert(plan_export_render(plan, rendered, &error) == PLAN_EXPORT_OK);
}

static Movement *movement_of(const RenderedPlan *rendered, Work **work) {
    PlanExportError error;
    PlanExportOptions options = plan_export_options_default();
    assert(rendered_plan_work(rendered, &options, test_knowledge(), work, &error) == PLAN_EXPORT_OK);
    return work_movement_at(*work, 0);
}

static const Instrument *piano(void) {
    const Instrument *found = knowledge_snapshot_instrument(test_knowledge(), "omt.instrument.piano");
    assert(found != NULL && found->has_keyboard);
    return found;
}

static size_t count_findings(Movement *movement, const PerformerPart *part, PlayabilityRule rule, bool any) {
    PlayabilityFinding found[4096];
    size_t count = 0;
    assert(playability_check(movement, part, piano(), found, 4096, &count) == REALIZATION_OK && count <= 4096);
    if (any) {
        return count;
    }
    size_t matching = 0;
    for (size_t i = 0; i < count; i++) {
        matching += found[i].rule == rule ? 1 : 0;
    }
    return matching;
}

/* Controller 64 messages in a MIDI file: those with value 127 and those with value 0. */
static void count_pedal_messages(const unsigned char *data, size_t size, size_t *down, size_t *up) {
    *down = *up = 0;
    for (size_t i = 0; i + 2 < size; i++) {
        if ((data[i] & 0xF0) == 0xB0 && data[i + 1] == 0x40) {
            *down += data[i + 2] == 0x7F ? 1 : 0;
            *up += data[i + 2] == 0x00 ? 1 : 0;
        }
    }
}

static size_t count_text(const char *text, const char *needle) {
    size_t count = 0;
    for (const char *at = strstr(text, needle); at != NULL; at = strstr(at + 1, needle)) {
        count++;
    }
    return count;
}

/* The theme in block chords, {fit, chords} and {fit, pattern}. */
static void test_theme(void) {
    char *json = compose("theme-block.json", false);
    Plan *plan = read_plan(json);
    free(json);
    RenderedPlan rendered;
    PlanExportError error;

    const PlanKeyboard chords = {PLAN_KEYBOARD_HANDS_FIT, PLAN_KEYBOARD_PEDAL_CHORDS};
    render(plan, &chords, &rendered);
    assert(rendered.has_keyboard && rendered.chord_count > 0);
    for (size_t i = 1; i < rendered.chord_count; i++) {
        assert(rational_cmp(rendered.chords[i - 1].start.value, rendered.chords[i].start.value) <= 0);
    }
    Work *work = NULL;
    Movement *movement = movement_of(&rendered, &work);
    PerformerPart *part = movement_part_named(movement, "piano");
    assert(part != NULL);
    assert(performer_part_pedal_count(part) == rendered.chord_count);
    assert(count_findings(movement, part, PLAYABILITY_OUT_OF_RANGE, true) == 0);
    work_destroy(work);

    unsigned char *midi = NULL;
    size_t size = 0;
    assert(rendered_plan_midi_bytes(test_knowledge(), &rendered, NULL, &midi, &size, &error) == PLAN_EXPORT_OK);
    size_t down, up;
    count_pedal_messages(midi, size, &down, &up);
    assert(down >= rendered.chord_count && up >= rendered.chord_count);
    free(midi);
    char *xml = NULL;
    assert(rendered_plan_musicxml_text(test_knowledge(), &rendered, NULL, &xml, &error) == PLAN_EXPORT_OK);
    assert(count_text(xml, "<pedal type=\"start\"") > 0 && count_text(xml, "<pedal type=\"stop\"") > 0);
    free(xml);
    rendered_plan_destroy(&rendered);

    /* the block pattern asks for a pedal on each chord of its accompaniment */
    const PlanKeyboard pattern = {PLAN_KEYBOARD_HANDS_FIT, PLAN_KEYBOARD_PEDAL_PATTERN};
    render(plan, &pattern, &rendered);
    assert(rendered.accompaniment_count > 0);
    movement = movement_of(&rendered, &work);
    part = movement_part_named(movement, "piano");
    assert(performer_part_pedal_count(part) > 0 && performer_part_pedal_count(part) <= rendered.chord_count);
    assert(count_findings(movement, part, PLAYABILITY_OUT_OF_RANGE, true) == 0);
    work_destroy(work);
    rendered_plan_destroy(&rendered);

    /* no pedal: no marking, no controller, and the fit still leaves no finding */
    const PlanKeyboard none = {PLAN_KEYBOARD_HANDS_FIT, PLAN_KEYBOARD_PEDAL_NONE};
    render(plan, &none, &rendered);
    movement = movement_of(&rendered, &work);
    part = movement_part_named(movement, "piano");
    assert(performer_part_pedal_count(part) == 0 && count_findings(movement, part, PLAYABILITY_OUT_OF_RANGE, true) == 0);
    work_destroy(work);
    rendered_plan_destroy(&rendered);
    plan_destroy(plan);
}

/* The ternary piece in Alberti bass: no pedal from the pattern, no finding after the fit, findings without it. */
static void test_ternary(void) {
    char *json = compose("ternary-alberti.json", true);
    Plan *plan = read_plan(json);
    free(json);
    RenderedPlan rendered;
    Work *work = NULL;

    const PlanKeyboard pattern = {PLAN_KEYBOARD_HANDS_FIT, PLAN_KEYBOARD_PEDAL_PATTERN};
    render(plan, &pattern, &rendered);
    Movement *movement = movement_of(&rendered, &work);
    PerformerPart *part = movement_part_named(movement, "piano");
    assert(performer_part_pedal_count(part) == 0);
    assert(count_findings(movement, part, PLAYABILITY_OUT_OF_RANGE, true) == 0);
    work_destroy(work);
    rendered_plan_destroy(&rendered);

    const PlanKeyboard lines = {PLAN_KEYBOARD_HANDS_LINES, PLAN_KEYBOARD_PEDAL_NONE};
    render(plan, &lines, &rendered);
    movement = movement_of(&rendered, &work);
    part = movement_part_named(movement, "piano");
    assert(performer_part_pedal_count(part) == 0);
    assert(count_findings(movement, part, PLAYABILITY_HAND_STRETCH, false) > 0);
    work_destroy(work);
    rendered_plan_destroy(&rendered);
    plan_destroy(plan);
}

/* A plan without keyboard choices renders the bytes its clone renders, with no pedal and no fit. */
static void test_without_keyboard(void) {
    const char *fixtures[] = {"theme-block.json", "ternary-alberti.json"};
    for (int i = 0; i < 2; i++) {
        char *json = compose(fixtures[i], i == 1);
        Plan *plan = read_plan(json);
        free(json);
        Plan *copy = NULL;
        assert(plan_keyboard(plan) == NULL && plan_clone(plan, &copy) == PLAN_OK && plan_keyboard(copy) == NULL);
        unsigned char *bytes[2] = {NULL, NULL};
        size_t sizes[2] = {0, 0};
        Plan *plans[2] = {plan, copy};
        for (int k = 0; k < 2; k++) {
            RenderedPlan rendered;
            PlanExportError error;
            memset(&rendered, 0, sizeof(rendered));
            assert(plan_export_render(plans[k], &rendered, &error) == PLAN_EXPORT_OK && !rendered.has_keyboard);
            assert(rendered_plan_midi_bytes(test_knowledge(), &rendered, NULL, &bytes[k], &sizes[k], &error) == PLAN_EXPORT_OK);
            size_t down, up;
            count_pedal_messages(bytes[k], sizes[k], &down, &up);
            assert(down == 0 && up == 0);
            rendered_plan_destroy(&rendered);
        }
        assert(sizes[0] == sizes[1] && memcmp(bytes[0], bytes[1], sizes[0]) == 0);
        free(bytes[0]);
        free(bytes[1]);
        plan_destroy(copy);
        plan_destroy(plan);
    }
}

int main(void) {
    test_theme();
    test_ternary();
    test_without_keyboard();
    puts("test_keyboard_render: all tests passed");
    return 0;
}
