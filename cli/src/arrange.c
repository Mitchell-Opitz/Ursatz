#include "arrange.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <common/files.h>

#include "address.h"
#include "cli_options.h"
#include "cli_tools.h"
#include "items.h"
#include "session.h"
#include "workflow.h"

/* The arrangement object of --ensemble or of the file --arrangement names: NULL after the failure was printed (*status is its exit status). */
static cJSON *read_arrangement(const CliArgs *args, int *status) {
    const char *ensemble = cli_value(args, "--ensemble");
    const char *file = cli_value(args, "--arrangement");
    if ((ensemble != NULL) == (file != NULL)) {
        *status = cli_fail(CLI_EXIT_UNSATISFIABLE, "arrange needs exactly one of --ensemble and --arrangement\n%s", cli_usage_of("arrange"));
        return NULL;
    }
    cJSON *arrangement = NULL;
    if (ensemble) {
        arrangement = cJSON_CreateObject();
        if (arrangement && !cJSON_AddStringToObject(arrangement, "ensemble", ensemble)) {
            cJSON_Delete(arrangement);
            arrangement = NULL;
        }
        if (!arrangement) {
            *status = cli_fail(CLI_EXIT_UNSATISFIABLE, "out of memory");
        }
        return arrangement;
    }
    char *text = NULL;
    if (!cli_read_file(file, &text, NULL)) {
        *status = cli_fail(CLI_EXIT_USAGE, "cannot read arrangement '%s': could not open '%s'", file, file);
        return NULL;
    }
    arrangement = cJSON_Parse(text);
    free(text);
    if (!cJSON_IsObject(arrangement)) {
        cJSON_Delete(arrangement);
        *status = cli_fail(CLI_EXIT_USAGE, "cannot read arrangement '%s': not a JSON object", file);
        return NULL;
    }
    return arrangement;
}

/* Writes the file atomically: 0, or CLI_EXIT_WRITE after printing the failure. */
static int write_output(const char *path, const void *data, size_t size, const char *what) {
    if (common_file_write_atomic(path, data, size, NULL) != URSATZ_OK) {
        return cli_fail(CLI_EXIT_WRITE, "%s export failed: could not write '%s'", what, path);
    }
    printf("%s written to %s\n", what, path);
    return 0;
}

/* The parts of the export response, one line each: <id>  <name>  <instrument>  program <n>. */
static void print_parts(const char *json) {
    cJSON *response = cJSON_Parse(json);
    const cJSON *part = NULL;
    printf("Parts:\n");
    cJSON_ArrayForEach(part, cJSON_GetObjectItemCaseSensitive(response, "parts")) {
        printf("  %s  %s  %s  program %.0f\n", cli_json_string(part, "id"), cli_json_string(part, "name"), cli_json_string(part, "instrument"),
               cli_json_number(part, "program"));
    }
    cJSON_Delete(response);
}

/* A plan file: the export with the arrangement, the files named written, the parts printed. */
static int arrange_plan_file(const CliArgs *args, const char *plan_path, cJSON *arrangement) {
    const char *midi_path = cli_value(args, "--midi");
    const char *musicxml_path = cli_value(args, "--musicxml");
    const char *out_path = cli_value(args, "--out");
    char *plan_text = NULL;
    if (!cli_read_file(plan_path, &plan_text, NULL)) {
        cJSON_Delete(arrangement);
        return cli_fail(CLI_EXIT_USAGE, "cannot read plan '%s': could not open '%s'", plan_path, plan_path);
    }
    cJSON *plan = cJSON_Parse(plan_text);
    free(plan_text);
    if (!plan) {
        cJSON_Delete(arrangement);
        return cli_fail(CLI_EXIT_USAGE, "cannot read plan '%s': not valid JSON", plan_path);
    }
    cJSON *request = cJSON_CreateObject();
    const char *tempo = cli_value(args, "--tempo");
    bool ok = request && cJSON_AddItemToObject(request, "plan", plan);
    if (ok) {
        plan = NULL;
        ok = cJSON_AddItemToObject(request, "arrangement", arrangement);
    }
    if (ok) {
        arrangement = NULL;
        ok = cJSON_AddBoolToObject(request, "midi", midi_path != NULL) && cJSON_AddBoolToObject(request, "musicxml", musicxml_path != NULL) &&
             cJSON_AddBoolToObject(request, "plan_file", true) && cJSON_AddBoolToObject(request, "parts", true) &&
             (!tempo || cJSON_AddStringToObject(request, "tempo", tempo));
    }
    if (!ok) {
        cJSON_Delete(plan);
        cJSON_Delete(arrangement);
        cJSON_Delete(request);
        return cli_fail(CLI_EXIT_UNSATISFIABLE, "out of memory");
    }
    CliResponse response;
    UrsatzStatus api_status = cli_composer("export", request, NULL, &response);
    cJSON_Delete(request);
    if (api_status != URSATZ_OK) {
        int status = cli_fail(api_status == URSATZ_ERR_REQUEST ? CLI_EXIT_USAGE : CLI_EXIT_UNSATISFIABLE, "%s%s%s", response.error.message,
                              response.error.path[0] ? " at " : "", response.error.path);
        cli_response_destroy(&response);
        return status;
    }
    int status = 0;
    if (out_path && response.plan_json) {
        status = write_output(out_path, response.plan_json, strlen(response.plan_json), "Plan");
    }
    if (status == 0 && midi_path) {
        status = write_output(midi_path, response.midi, response.midi_size, "MIDI");
    }
    if (status == 0 && musicxml_path && response.musicxml) {
        status = write_output(musicxml_path, response.musicxml, strlen(response.musicxml), "MusicXML");
    }
    if (status == 0 && response.json) {
        print_parts(response.json);
    }
    cli_response_destroy(&response);
    return status;
}

int run_arrange(const CliArgs *args) {
    int status = 0;
    cJSON *arrangement = read_arrangement(args, &status);
    if (!arrangement) {
        return status;
    }
    if (args->input_count == 0) {
        cJSON_Delete(arrangement);
        return cli_fail(CLI_EXIT_USAGE, "arrange needs a plan file or an item address\n%s", cli_usage_of("arrange"));
    }
    if (cli_is_address(args->inputs[0])) {
        return run_arrange_item(args, arrangement);
    }
    return arrange_plan_file(args, args->inputs[0], arrangement);
}
