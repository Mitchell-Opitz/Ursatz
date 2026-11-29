#include "extract.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include "cli_options.h"
#include "cli_params.h"
#include "cli_tools.h"
#include "flags.h"
#include "session.h"

/* The entry added to the data folder as hers (knowledge.add) through the open session: 0, or the exit status after printing why not. */
static int keep_entry(CliSession *session, const cJSON *entry) {
    cJSON *command = cJSON_CreateObject();
    cJSON *params = command ? cJSON_AddObjectToObject(command, "params") : NULL;
    if (!params || !cJSON_AddStringToObject(command, "command", "knowledge.add") || !cJSON_AddItemToObject(params, "entry", cJSON_Duplicate(entry, true))) {
        cJSON_Delete(command);
        return cli_fail(CLI_EXIT_UNSATISFIABLE, "out of memory");
    }
    WorkshopReply reply;
    UrsatzError error;
    memset(&error, 0, sizeof error);
    UrsatzStatus made = cli_session_command(session, command, NULL, &reply, &error);
    cJSON_Delete(command);
    workshop_reply_destroy(&reply);
    if (made != URSATZ_OK) {
        return cli_fail(made == URSATZ_ERR_REQUEST || made == URSATZ_ERR_CONFLICT ? CLI_EXIT_USAGE : CLI_EXIT_UNSATISFIABLE, "%s%s%s", error.message,
                        error.path[0] ? " at " : "", error.path);
    }
    return 0;
}

int run_extract(const CliArgs *args) {
    const char *path = args->input_count > 0 ? args->inputs[0] : NULL;
    if (!path) {
        return cli_needs("extract", "an input file", true);
    }
    const char *part = cli_value(args, "--part");
    const char *staff = cli_value(args, "--staff");
    const char *bars = cli_value(args, "--bars");
    const char *name = cli_value(args, "--name");
    const char *layer = cli_value(args, "--layer");
    unsigned long part_number = 0;
    unsigned long staff_number = 0;
    int first = 0;
    int last = 0;
    if (!part || !bars || !name) {
        return cli_fail(CLI_EXIT_USAGE, "extract needs --part <n>, --bars <first>-<last> and --name <name>\n%s", cli_usage_of("extract"));
    }
    if (!cli_whole_number(part, 1000, &part_number)) {
        return cli_fail(CLI_EXIT_USAGE, "--part must be a whole number from 0, not '%s'", part);
    }
    if (staff && (!cli_whole_number(staff, 1000, &staff_number) || staff_number < 1)) {
        return cli_fail(CLI_EXIT_USAGE, "--staff must be a whole number from 1, not '%s'", staff);
    }
    if (!cli_parse_measure_range(bars, &first, &last) || first < 1) {
        return cli_fail(CLI_EXIT_USAGE, "--bars must be <first>-<last> from bar 1, as in 2-5, not '%s'", bars);
    }
    if (layer && strcmp(layer, "bass") != 0 && strcmp(layer, "chords") != 0 && strcmp(layer, "arpeggio") != 0 && strcmp(layer, "pad") != 0) {
        return cli_fail(CLI_EXIT_USAGE, "--layer must be bass, chords, arpeggio or pad, not '%s'", layer);
    }
    cJSON *params = cJSON_CreateObject();
    bool ok = params && cJSON_AddStringToObject(params, "path", path) && cJSON_AddNumberToObject(params, "part", (double)part_number) &&
              (!staff || cJSON_AddNumberToObject(params, "staff", (double)staff_number)) && cJSON_AddStringToObject(params, "bars", bars) &&
              cJSON_AddStringToObject(params, "name", name) && (!layer || cJSON_AddStringToObject(params, "layer", layer));
    /* With --keep the data folder is opened first and the extraction is its query knowledge.extract; without, the tool extract needs no folder. */
    bool keep = cli_switch(args, "--keep");
    CliSession *session = NULL;
    Workshop *workshop = keep ? NULL : cli_tools();
    int opened = ok && keep ? cli_session_open(cli_global(), &session) : 0;
    if (opened != 0) {
        cJSON_Delete(params);
        return opened;
    }
    if (!ok || (!keep && !workshop)) {
        cJSON_Delete(params);
        return cli_fail(CLI_EXIT_USAGE, ok ? "a knowledge snapshot is required" : "out of memory");
    }
    WorkshopReply reply;
    UrsatzError error;
    memset(&error, 0, sizeof error);
    UrsatzStatus status = keep ? cli_session_query(session, "knowledge.extract", params, &reply, &error)
                               : workshop_tool(workshop, "extract", params, NULL, &reply, &error);
    cJSON_Delete(params);
    if (status != URSATZ_OK) {
        workshop_reply_destroy(&reply);
        if (session) {
            cli_session_close(session);
        }
        return cli_fail(status == URSATZ_ERR_ALLOC || status == URSATZ_ERR_INTERNAL ? CLI_EXIT_UNSATISFIABLE : CLI_EXIT_USAGE, "%s: %s", path, error.message);
    }
    const cJSON *entry = cJSON_GetObjectItemCaseSensitive(reply.json, "entry");
    int result = 0;
    if (!cJSON_IsObject(entry)) {
        result = cli_fail(CLI_EXIT_UNSATISFIABLE, "the extraction gave no entry");
    } else {
        cli_print_json(entry);
        if (keep) {
            result = keep_entry(session, entry);
            if (result == 0) {
                printf("kept %s\n", cJSON_GetObjectItemCaseSensitive(entry, "id")->valuestring);
            }
        }
    }
    workshop_reply_destroy(&reply);
    if (session) {
        cli_session_close(session);
    }
    return result;
}
