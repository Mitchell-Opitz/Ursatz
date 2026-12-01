#include "render.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <cJSON.h>

#include <common/files.h>

#include "address.h"
#include "cli_options.h"
#include "items.h"
#include "cli_tools.h"

/* Writes the file atomically (common_file_write_atomic), so a failure leaves no half-written file at path. */
static bool write_file_atomically(const char *path, const void *data, size_t size, char *message, size_t message_size) {
    if (common_file_write_atomic(path, data, size, NULL) != URSATZ_OK) {
        snprintf(message, message_size, "could not write '%s'", path);
        return false;
    }
    return true;
}

/* The skipped lane spans of the API's export response, one line each. */
static void report_skipped(const char *json) {
    cJSON *response = cJSON_Parse(json);
    const cJSON *skip = NULL;
    cJSON_ArrayForEach(skip, cJSON_GetObjectItemCaseSensitive(response, "skipped")) {
        fprintf(stderr, "Skipped lane span %.0f (%s): %s\n", cJSON_GetObjectItemCaseSensitive(skip, "span")->valuedouble,
                cJSON_GetObjectItemCaseSensitive(skip, "lane")->valuestring,
                cJSON_GetObjectItemCaseSensitive(skip, "reason")->valuestring);
    }
    cJSON_Delete(response);
}

/* Prints the API's refusal as the export command always has and returns the exit status. */
static int report_export_error(const UrsatzError *error, const char *plan_path, const char *tempo_text) {
    static const char READ[] = "cannot read plan";
    static const char RENDER[] = "cannot render plan";
    if (strncmp(error->path, "/keyboard", 9) == 0) {
        /* a word --hands or --pedal does not take (R-835) */
        fprintf(stderr, "Error: %s\n", error->message);
        return CLI_EXIT_UNSATISFIABLE;
    }
    if (strcmp(error->path, "/tempo") == 0) {
        fprintf(stderr,
                "Error: --tempo must be from 20 to 400 quarter notes per minute, a whole number or a fraction like "
                "195/2, not '%s'\n",
                tempo_text);
    } else if (strncmp(error->message, READ, sizeof(READ) - 1) == 0) {
        fprintf(stderr, "Error: cannot read plan '%s'%s\n", plan_path, error->message + sizeof(READ) - 1);
    } else if (strncmp(error->message, RENDER, sizeof(RENDER) - 1) == 0) {
        fprintf(stderr, "Error: cannot render plan '%s'\n", plan_path);
    } else {
        fprintf(stderr, "Error: %s\n", error->message);
    }
    return 1;
}

/* The keyboard choices of the render flags (R-835): --hands and --pedal, NULL for a flag not given. */
typedef struct {
    const char *hands;
    const char *pedal;
} Keyboard;

/* The export request for the plan (held by reference): the files asked for, "parts" to list the parts, "part" to write that one part alone, "keyboard" with the
   flags given (one alone: the other is the API's default). NULL when out of memory. */
static cJSON *export_request(cJSON *plan, bool midi, bool musicxml, bool plain_midi, const char *tempo_text, bool list_parts, const char *part_id,
                             const Keyboard *keyboard) {
    cJSON *request = cJSON_CreateObject();
    bool ok = request && cJSON_AddItemReferenceToObject(request, "plan", plan) && cJSON_AddBoolToObject(request, "midi", midi) &&
              cJSON_AddBoolToObject(request, "musicxml", musicxml) && cJSON_AddBoolToObject(request, "plain_midi", plain_midi) &&
              (!tempo_text || cJSON_AddStringToObject(request, "tempo", tempo_text)) && (!list_parts || cJSON_AddBoolToObject(request, "parts", true)) &&
              (!part_id || cJSON_AddStringToObject(request, "part", part_id));
    if (ok && (keyboard->hands || keyboard->pedal)) {
        cJSON *member = cJSON_AddObjectToObject(request, "keyboard");
        ok = member && (!keyboard->hands || cJSON_AddStringToObject(member, "hands", keyboard->hands)) &&
             (!keyboard->pedal || cJSON_AddStringToObject(member, "pedal", keyboard->pedal));
    }
    if (!ok) {
        cJSON_Delete(request);
        return NULL;
    }
    return request;
}

/* Writes the MIDI file and the MusicXML of a response to the paths (either may be NULL): 0, or 1 after printing the failure. */
static int write_response(const CliResponse *response, const char *midi_path, const char *musicxml_path) {
    int status = 0;
    char message[160];
    if (midi_path && !write_file_atomically(midi_path, response->midi, response->midi_size, message, sizeof message)) {
        fprintf(stderr, "Error: MIDI export failed: %s\n", message);
        status = 1;
    } else if (midi_path) {
        printf("MIDI written to %s\n", midi_path);
    }
    if (musicxml_path &&
        !write_file_atomically(musicxml_path, response->musicxml, strlen(response->musicxml), message, sizeof message)) {
        fprintf(stderr, "Error: MusicXML export failed: %s\n", message);
        status = 1;
    } else if (musicxml_path) {
        printf("MusicXML written to %s\n", musicxml_path);
    }
    return status;
}

/* The path of a part's file: path with ".<part id>" put before its extension (r.mid -> r.trumpets.mid). false when it does not fit. */
static bool part_path(const char *path, const char *part_id, char *out, size_t size) {
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    size_t stem = dot && (!slash || dot > slash) ? (size_t)(dot - path) : strlen(path);
    int length = snprintf(out, size, "%.*s.%s%s", (int)stem, path, part_id, path + stem);
    return length > 0 && (size_t)length < size;
}

/* One export a part, written beside the files named: 0 or the exit status. */
static int render_parts(cJSON *plan, const char *plan_path, const char *midi_path, const char *musicxml_path, const char *tempo_text, bool plain_midi,
                        const Keyboard *keyboard, const cJSON *parts) {
    int status = 0;
    const cJSON *part = NULL;
    cJSON_ArrayForEach(part, parts) {
        const cJSON *id = cJSON_GetObjectItemCaseSensitive(part, "id");
        if (!cJSON_IsString(id) || status != 0) {
            continue;
        }
        char midi_part[1024];
        char musicxml_part[1024];
        if ((midi_path && !part_path(midi_path, id->valuestring, midi_part, sizeof midi_part)) ||
            (musicxml_path && !part_path(musicxml_path, id->valuestring, musicxml_part, sizeof musicxml_part))) {
            fprintf(stderr, "Error: the file name of part '%s' is too long\n", id->valuestring);
            status = 1;
            break;
        }
        cJSON *request = export_request(plan, midi_path != NULL, musicxml_path != NULL, plain_midi, tempo_text, false, id->valuestring, keyboard);
        if (!request) {
            fprintf(stderr, "Error: out of memory\n");
            return 1;
        }
        CliResponse response;
        UrsatzStatus api_status = cli_composer("export", request, NULL, &response);
        cJSON_Delete(request);
        if (api_status != URSATZ_OK) {
            status = report_export_error(&response.error, plan_path, tempo_text);
        } else {
            status = write_response(&response, midi_path ? midi_part : NULL, musicxml_path ? musicxml_part : NULL);
        }
        cli_response_destroy(&response);
    }
    return status;
}

/* Prints each finding of the response's `playability` as a line: "playability <part> bar <b> beat <x>: <message>". */
static void report_playability(const char *json) {
    cJSON *response = cJSON_Parse(json);
    const cJSON *finding = NULL;
    cJSON_ArrayForEach(finding, cJSON_GetObjectItemCaseSensitive(response, "playability")) {
        const cJSON *part = cJSON_GetObjectItemCaseSensitive(finding, "part");
        const cJSON *bar = cJSON_GetObjectItemCaseSensitive(finding, "bar");
        const cJSON *beat = cJSON_GetObjectItemCaseSensitive(finding, "beat");
        const cJSON *numerator = cJSON_GetObjectItemCaseSensitive(beat, "numerator");
        const cJSON *denominator = cJSON_GetObjectItemCaseSensitive(beat, "denominator");
        const cJSON *message = cJSON_GetObjectItemCaseSensitive(finding, "message");
        if (!cJSON_IsString(part) || !cJSON_IsNumber(bar) || !cJSON_IsNumber(numerator) || !cJSON_IsNumber(denominator) || !cJSON_IsString(message)) {
            continue;
        }
        if (denominator->valuedouble == 1) {
            printf("playability %s bar %.0f beat %.0f: %s\n", part->valuestring, bar->valuedouble, numerator->valuedouble, message->valuestring);
        } else {
            printf("playability %s bar %.0f beat %.0f/%.0f: %s\n", part->valuestring, bar->valuedouble, numerator->valuedouble,
                   denominator->valuedouble, message->valuestring);
        }
    }
    cJSON_Delete(response);
}

int cli_render_plan(cJSON *plan, const char *plan_path, const char *midi_path, const char *musicxml_path, const char *tempo_text, bool plain_midi,
                    bool parts, const char *hands, const char *pedal) {
    const Keyboard keyboard = {hands, pedal};
    cJSON *request = export_request(plan, midi_path != NULL, musicxml_path != NULL, plain_midi, tempo_text, parts, NULL, &keyboard);
    if (!request) {
        fprintf(stderr, "Error: out of memory\n");
        cJSON_Delete(plan);
        return 1;
    }
    CliResponse response;
    UrsatzStatus api_status = cli_composer("export", request, NULL, &response);
    cJSON_Delete(request);
    if (api_status != URSATZ_OK) {
        int status = report_export_error(&response.error, plan_path, tempo_text);
        cli_response_destroy(&response);
        cJSON_Delete(plan);
        return status;
    }
    report_skipped(response.json);

    int status = write_response(&response, midi_path, musicxml_path);
    if (status == 0) {
        report_playability(response.json);
    }
    if (status == 0 && parts) {
        cJSON *document = cJSON_Parse(response.json);
        status = render_parts(plan, plan_path, midi_path, musicxml_path, tempo_text, plain_midi, &keyboard,
                              cJSON_GetObjectItemCaseSensitive(document, "parts"));
        cJSON_Delete(document);
    }
    cli_response_destroy(&response);
    cJSON_Delete(plan);
    return status;
}

int run_render(const CliArgs *args) {
    if (args->input_count > 0 && cli_is_address(args->inputs[0])) {
        return run_render_item(args);
    }
    const char *plan_path = args->input_count > 0 ? args->inputs[0] : NULL;
    const char *midi_path = cli_value(args, "--midi");
    const char *musicxml_path = cli_value(args, "--musicxml");
    const char *tempo_text = cli_value(args, "--tempo");
    bool plain_midi = cli_switch(args, "--plain-midi");
    bool parts = cli_switch(args, "--parts");
    if (!plan_path || (!midi_path && !musicxml_path)) {
        fprintf(stderr, "Error: render needs a plan file and at least one of --midi or --musicxml\n");
        fprintf(stderr, "%s\n", cli_usage_of("render"));
        return 1;
    }

    char *plan_text = NULL;
    size_t plan_size = 0;
    if (!cli_read_file(plan_path, &plan_text, &plan_size)) {
        fprintf(stderr, "Error: cannot read plan '%s': could not open '%s'\n", plan_path, plan_path);
        return 1;
    }
    cJSON *plan = cJSON_Parse(plan_text);
    free(plan_text);
    if (!plan) {
        fprintf(stderr, "Error: cannot read plan '%s': not valid JSON\n", plan_path);
        return 1;
    }
    return cli_render_plan(plan, plan_path, midi_path, musicxml_path, tempo_text, plain_midi, parts, cli_value(args, "--hands"), cli_value(args, "--pedal"));
}

