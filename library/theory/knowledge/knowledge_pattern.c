#include <string.h>

#include "theory/knowledge/knowledge_internal.h"
#include "theory/knowledge/percussion_map.h"

/* K11 pattern: a rhythm cell (content.meter, rhythm, jobs), an accompaniment (content.grid, steps, by_meter, compound, planing, layer, character) or a drum groove (content.meter, grid, rows, fill, character). */

static const char *const METERS[] = {"2/4", "3/4", "4/4", "6/8"};
static const unsigned BAR_UNITS[] = {48, 72, 96, 72}; /* a bar of each meter in 96ths of a whole note */
static const char *const JOBS[] = {"running", "long", "syncopated", "cadence"};
static const char *const GRIDS[] = {"beat", "eighth"};
static const char *const ROLES[] = {"root", "third", "fifth", "seventh", "color", "bass"};
static const char *const LAYERS[] = {"chords", "bass", "arpeggio", "pad"};
static const char *const CHARACTERS[] = {"lyrical", "driving", "dance", "calm", "bright", "dark"};

/* The 96ths of a whole note a duration token (a letter, then up to two dots or a 3, then an optional tie) fills; 0 when it is none. */
static unsigned duration_units(const char *text) {
    static const char LETTERS[] = "whqest";
    static const unsigned UNITS[] = {96, 48, 24, 12, 6, 3};
    const char *letter = text[0] != '\0' ? strchr(LETTERS, text[0]) : NULL;
    if (letter == NULL) {
        return 0;
    }
    unsigned units = UNITS[letter - LETTERS];
    const char *rest = text + 1;
    unsigned result = units;
    if (rest[0] == '3') {
        result = units * 2 / 3;
        rest++;
    } else if (rest[0] == '.' && rest[1] == '.') {
        result = units * 7 / 4;
        rest += 2;
    } else if (rest[0] == '.') {
        result = units * 3 / 2;
        rest++;
    }
    if (rest[0] == '~') {
        rest++;
    }
    return rest[0] == '\0' ? result : 0;
}

/* Why `text` is not one bar of `meter` ("x:e x:q r:h"), or NULL. */
static const char *rhythm_problem(const char *text, size_t meter) {
    char copy[256];
    if (strlen(text) >= sizeof(copy)) {
        return "too long";
    }
    strcpy(copy, text);
    unsigned total = 0;
    size_t tokens = 0;
    for (char *token = strtok(copy, " "); token != NULL; token = strtok(NULL, " ")) {
        unsigned units = (token[0] == 'x' || token[0] == 'r') && token[1] == ':' ? duration_units(token + 2) : 0;
        if (units == 0) {
            return "not a note-list token: x or r, a colon, a duration letter with dots, 3 or ~";
        }
        total += units;
        tokens++;
    }
    if (tokens == 0) {
        return "empty";
    }
    return total == BAR_UNITS[meter] ? NULL : "the durations do not fill one bar of the meter";
}

/* A role step {"role", "octave", "or"} (R-792) into step; NULL, or why it is not one. */
static const char *read_role_step(const cJSON *item, PatternStep *step) {
    static const char *const BAD = "a role step is not {\"role\": root, third, fifth, seventh, color or bass}";
    int role = knowledge_word_index(knowledge_string_of(knowledge_member(item, "role")), ROLES, 6);
    if (role < 0) {
        return BAD;
    }
    step->kind = PATTERN_STEP_ROLE;
    step->role = (PatternRole)role;
    const cJSON *octave = knowledge_member(item, "octave");
    if (octave != NULL && !knowledge_in_range(octave, 0, 2)) {
        return "a role step's octave is not an integer from 0 to 2";
    }
    step->octave = octave != NULL ? (unsigned char)octave->valueint : 0;
    const cJSON *or_list = knowledge_member(item, "or");
    if (or_list != NULL) {
        int size = cJSON_IsArray(or_list) ? cJSON_GetArraySize(or_list) : -1;
        if (size < 1 || size > PATTERN_OR_MAX) {
            return "a role step's or is not 1 to 3 roles";
        }
        const cJSON *other;
        cJSON_ArrayForEach(other, or_list) {
            int named = knowledge_word_index(knowledge_string_of(other), ROLES, 6);
            if (named < 0) {
                return "a role step's or names a role that is not root, third, fifth, seventh, color or bass";
            }
            step->or[step->or_count++] = (PatternRole)named;
        }
    }
    return NULL;
}

static const char *read_steps(const cJSON *list, PatternStep *out, size_t *count) {
    int size = cJSON_IsArray(list) ? cJSON_GetArraySize(list) : -1;
    if (size < 1 || size > PATTERN_STEP_MAX) {
        return "not 1 to 16 steps";
    }
    *count = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, list) {
        PatternStep *step = &out[(*count)++];
        memset(step, 0, sizeof *step);
        if (cJSON_IsString(item) && strcmp(item->valuestring, "rest") == 0) {
            step->kind = PATTERN_STEP_REST;
        } else if (cJSON_IsString(item) && strcmp(item->valuestring, "chord") == 0) {
            step->kind = PATTERN_STEP_CHORD;
        } else if (cJSON_IsObject(item) && knowledge_member(item, "member") != NULL) {
            const cJSON *member = knowledge_member(item, "member");
            if (!knowledge_in_range(member, 0, 7)) {
                return "a member step is not an integer from 0 to 7";
            }
            step->kind = PATTERN_STEP_MEMBER;
            step->member = member->valueint;
        } else if (cJSON_IsObject(item) && knowledge_in_range(knowledge_member(item, "bass_octave"), 1, 1)) {
            step->kind = PATTERN_STEP_BASS_OCTAVE;
        } else if (cJSON_IsObject(item) && knowledge_member(item, "role") != NULL) {
            const char *problem = read_role_step(item, step);
            if (problem != NULL) {
                return problem;
            }
        } else {
            return "a step is not rest, chord, {\"member\": 0 to 7}, {\"bass_octave\": 1} or {\"role\": ...}";
        }
    }
    return NULL;
}

static KnowledgeStatus read_rhythm(Slot *slot, const cJSON *content, const char *path, char *message, size_t message_size) {
    const char *id = slot->entry.id;
    PatternRhythm *rhythm = &slot->pattern.rhythm;
    const char *meter_text = knowledge_string_of(knowledge_member(content, "meter"));
    int meter = knowledge_word_index(meter_text, METERS, 4);
    if (meter < 0) {
        knowledge_fail(message, message_size, path, id, "content.meter", "not 2/4, 3/4, 4/4 or 6/8");
        return KNOWLEDGE_ERR_FIELD;
    }
    const char *text = knowledge_string_of(knowledge_member(content, "rhythm"));
    const char *problem = text == NULL ? "missing" : rhythm_problem(text, (size_t)meter);
    if (problem != NULL) {
        knowledge_fail(message, message_size, path, id, "content.rhythm", problem);
        return KNOWLEDGE_ERR_FIELD;
    }
    const cJSON *jobs = knowledge_member(content, "jobs");
    int count = cJSON_IsArray(jobs) ? cJSON_GetArraySize(jobs) : -1;
    if (count < 1 || count > 3) {
        knowledge_fail(message, message_size, path, id, "content.jobs", "not 1 to 3 jobs");
        return KNOWLEDGE_ERR_FIELD;
    }
    const cJSON *item;
    cJSON_ArrayForEach(item, jobs) {
        int job = knowledge_word_index(knowledge_string_of(item), JOBS, 4);
        if (job < 0 || (rhythm->jobs & (1u << job)) != 0) {
            knowledge_fail(message, message_size, path, id, "content.jobs", "a job is not running, long, syncopated or cadence, or is given twice");
            return KNOWLEDGE_ERR_FIELD;
        }
        rhythm->jobs |= 1u << job;
    }
    rhythm->meter = METERS[meter];
    rhythm->rhythm = knowledge_own(slot, text);
    return rhythm->rhythm == NULL ? KNOWLEDGE_ERR_ALLOC : KNOWLEDGE_OK;
}

static KnowledgeStatus read_accompaniment(Slot *slot, const cJSON *content, const char *path, char *message, size_t message_size) {
    const char *id = slot->entry.id;
    PatternAccompaniment *accompaniment = &slot->pattern.accompaniment;
    int grid = knowledge_word_index(knowledge_string_of(knowledge_member(content, "grid")), GRIDS, 2);
    if (grid < 0) {
        knowledge_fail(message, message_size, path, id, "content.grid", "not beat or eighth");
        return KNOWLEDGE_ERR_FIELD;
    }
    accompaniment->beat_grid = grid == 0;
    const cJSON *compound = knowledge_member(content, "compound");
    if (compound != NULL && !cJSON_IsBool(compound)) {
        knowledge_fail(message, message_size, path, id, "content.compound", "not a boolean");
        return KNOWLEDGE_ERR_FIELD;
    }
    accompaniment->compound = compound == NULL || cJSON_IsTrue(compound);
    const cJSON *planing = knowledge_member(content, "planing");
    if (planing != NULL && !cJSON_IsBool(planing)) {
        knowledge_fail(message, message_size, path, id, "content.planing", "not a boolean");
        return KNOWLEDGE_ERR_FIELD;
    }
    accompaniment->planing = planing != NULL && cJSON_IsTrue(planing);
    const cJSON *layer = knowledge_member(content, "layer");
    int layer_index = layer == NULL ? 0 : knowledge_word_index(knowledge_string_of(layer), LAYERS, 4);
    if (layer_index < 0) {
        knowledge_fail(message, message_size, path, id, "content.layer", "not bass, chords, arpeggio or pad");
        return KNOWLEDGE_ERR_FIELD;
    }
    accompaniment->layer = (PatternLayer)layer_index;
    const cJSON *pedal = knowledge_member(content, "pedal");
    if (pedal != NULL) {
        const char *word = knowledge_string_of(pedal);
        if (word == NULL || (strcmp(word, "chord") != 0 && strcmp(word, "none") != 0)) {
            knowledge_fail(message, message_size, path, id, "content.pedal", "not chord or none");
            return KNOWLEDGE_ERR_FIELD;
        }
        accompaniment->pedal = strcmp(word, "chord") == 0 ? PATTERN_PEDAL_CHORD : PATTERN_PEDAL_NONE;
    }
    const cJSON *character = knowledge_member(content, "character");
    if (character != NULL) {
        int size = cJSON_IsArray(character) ? cJSON_GetArraySize(character) : -1;
        if (size < 1 || size > PATTERN_CHARACTER_MAX) {
            knowledge_fail(message, message_size, path, id, "content.character", "not 1 to 4 words");
            return KNOWLEDGE_ERR_FIELD;
        }
        const cJSON *word;
        cJSON_ArrayForEach(word, character) {
            int index = knowledge_word_index(knowledge_string_of(word), CHARACTERS, 6);
            if (index < 0) {
                knowledge_fail(message, message_size, path, id, "content.character", "a word is not lyrical, driving, dance, calm, bright or dark");
                return KNOWLEDGE_ERR_FIELD;
            }
            accompaniment->character[accompaniment->character_count++] = CHARACTERS[index];
        }
    }
    const char *problem = read_steps(knowledge_member(content, "steps"), accompaniment->steps, &accompaniment->step_count);
    if (problem != NULL) {
        knowledge_fail(message, message_size, path, id, "content.steps", problem);
        return KNOWLEDGE_ERR_FIELD;
    }
    const cJSON *by_meter = knowledge_member(content, "by_meter");
    if (by_meter == NULL) {
        return KNOWLEDGE_OK;
    }
    if (!cJSON_IsObject(by_meter)) {
        knowledge_fail(message, message_size, path, id, "content.by_meter", "not an object");
        return KNOWLEDGE_ERR_FIELD;
    }
    const cJSON *item;
    cJSON_ArrayForEach(item, by_meter) {
        if (knowledge_word_index(item->string, METERS, 4) < 0 || accompaniment->meter_count == PATTERN_METER_MAX) {
            knowledge_fail(message, message_size, path, id, "content.by_meter", "a key is not 2/4, 3/4, 4/4 or 6/8");
            return KNOWLEDGE_ERR_FIELD;
        }
        size_t at = accompaniment->meter_count++;
        strcpy(accompaniment->meters[at].meter, item->string);
        problem = read_steps(item, accompaniment->meters[at].steps, &accompaniment->meters[at].step_count);
        if (problem != NULL) {
            knowledge_fail(message, message_size, path, id, "content.by_meter", problem);
            return KNOWLEDGE_ERR_FIELD;
        }
    }
    return KNOWLEDGE_OK;
}

/* Reads the rows of a groove's `rows` or `fill` object: each member a drum of the percussion map and a text of x and . of `units` characters. Sorted by key. */
static const char *read_groove_rows(const cJSON *object, size_t units, PatternGrooveRow *rows, size_t *count) {
    const cJSON *item;
    *count = 0;
    if (!cJSON_IsObject(object)) {
        return "not an object of drum names";
    }
    cJSON_ArrayForEach(item, object) {
        const PercussionKey *drum = percussion_map_drum(item->string);
        if (drum == NULL) {
            return "a name is not a drum of the percussion map (kick, side-stick, snare, clap, floor-tom, closed-hat, pedal-hat, low-tom, open-hat, mid-tom, crash, high-tom, ride, ride-bell, tambourine, cowbell)";
        }
        const char *text = knowledge_string_of(item);
        if (*count == PATTERN_GROOVE_ROWS_MAX) {
            return "more than 8 drums";
        }
        if (text == NULL || strlen(text) != units) {
            return "a row is not a text of one character for each grid unit of a bar";
        }
        for (size_t i = 0; i < units; i++) {
            if (text[i] != 'x' && text[i] != '.') {
                return "a row holds only x and .";
            }
        }
        PatternGrooveRow *row = &rows[(*count)++];
        row->key = drum->key;
        strcpy(row->hits, text);
    }
    for (size_t i = 1; i < *count; i++) {
        for (size_t j = i; j > 0 && rows[j - 1].key > rows[j].key; j--) {
            PatternGrooveRow swap = rows[j];
            rows[j] = rows[j - 1];
            rows[j - 1] = swap;
        }
    }
    return NULL;
}

static KnowledgeStatus read_groove(Slot *slot, const cJSON *content, const char *path, char *message, size_t message_size) {
    const char *id = slot->entry.id;
    PatternGroove *groove = &slot->pattern.groove;
    static const int BEATS[] = {2, 3, 4, 6};
    static const int UNITS[] = {4, 6, 8, 6}; /* the eighths of a bar of each meter */
    int meter = knowledge_word_index(knowledge_string_of(knowledge_member(content, "meter")), METERS, 4);
    if (meter < 0) {
        knowledge_fail(message, message_size, path, id, "content.meter", "not 2/4, 3/4, 4/4 or 6/8");
        return KNOWLEDGE_ERR_FIELD;
    }
    const char *grid_words[] = {"eighth", "sixteenth"};
    int grid = knowledge_word_index(knowledge_string_of(knowledge_member(content, "grid")), grid_words, 2);
    if (grid < 0) {
        knowledge_fail(message, message_size, path, id, "content.grid", "not eighth or sixteenth");
        return KNOWLEDGE_ERR_FIELD;
    }
    groove->beats_per_bar = BEATS[meter];
    groove->beat_unit = meter == 3 ? 8 : 4;
    groove->sixteenth = grid == 1;
    groove->units = (size_t)UNITS[meter] * (grid == 1 ? 2 : 1);
    const char *problem = read_groove_rows(knowledge_member(content, "rows"), groove->units, groove->rows, &groove->row_count);
    if (problem == NULL && groove->row_count == 0) {
        problem = "no drum";
    }
    if (problem != NULL) {
        knowledge_fail(message, message_size, path, id, "content.rows", problem);
        return KNOWLEDGE_ERR_FIELD;
    }
    const cJSON *fill = knowledge_member(content, "fill");
    if (fill != NULL) {
        problem = read_groove_rows(fill, groove->units, groove->fill, &groove->fill_count);
        if (problem != NULL) {
            knowledge_fail(message, message_size, path, id, "content.fill", problem);
            return KNOWLEDGE_ERR_FIELD;
        }
    }
    int keys[2 * PATTERN_GROOVE_ROWS_MAX];
    size_t distinct = 0;
    for (size_t i = 0; i < groove->row_count + groove->fill_count; i++) {
        int key = i < groove->row_count ? groove->rows[i].key : groove->fill[i - groove->row_count].key;
        bool seen = false;
        for (size_t k = 0; k < distinct; k++) {
            seen = seen || keys[k] == key;
        }
        if (!seen) {
            keys[distinct++] = key;
        }
    }
    if (distinct > PATTERN_GROOVE_ROWS_MAX) {
        knowledge_fail(message, message_size, path, id, "content.rows", "more than 8 distinct drums across the rows and the fill");
        return KNOWLEDGE_ERR_FIELD;
    }
    const cJSON *character = knowledge_member(content, "character");
    if (character != NULL) {
        int size = cJSON_IsArray(character) ? cJSON_GetArraySize(character) : -1;
        if (size < 1 || size > PATTERN_CHARACTER_MAX) {
            knowledge_fail(message, message_size, path, id, "content.character", "not 1 to 4 words");
            return KNOWLEDGE_ERR_FIELD;
        }
        const cJSON *word;
        cJSON_ArrayForEach(word, character) {
            int index = knowledge_word_index(knowledge_string_of(word), CHARACTERS, 6);
            if (index < 0) {
                knowledge_fail(message, message_size, path, id, "content.character", "a word is not lyrical, driving, dance, calm, bright or dark");
                return KNOWLEDGE_ERR_FIELD;
            }
            groove->character[groove->character_count++] = CHARACTERS[index];
        }
    }
    return KNOWLEDGE_OK;
}

KnowledgeStatus knowledge_pattern_read(Slot *slot, const cJSON *entry, const char *subtype, const char *path, char *message,
                                       size_t message_size) {
    const cJSON *content = knowledge_member(entry, "content");
    slot->pattern.id = slot->entry.id;
    slot->pattern.name = slot->entry.name;
    if (!cJSON_IsObject(content) || subtype == NULL ||
        (strcmp(subtype, "rhythm") != 0 && strcmp(subtype, "accompaniment") != 0 && strcmp(subtype, "groove") != 0)) {
        knowledge_fail(message, message_size, path, slot->entry.id, "subtype", "not rhythm, accompaniment or groove");
        return KNOWLEDGE_ERR_FIELD;
    }
    if (strcmp(subtype, "groove") == 0) {
        slot->pattern.kind = PATTERN_KIND_GROOVE;
        return read_groove(slot, content, path, message, message_size);
    }
    slot->pattern.kind = strcmp(subtype, "rhythm") == 0 ? PATTERN_KIND_RHYTHM : PATTERN_KIND_ACCOMPANIMENT;
    return slot->pattern.kind == PATTERN_KIND_RHYTHM ? read_rhythm(slot, content, path, message, message_size)
                                                     : read_accompaniment(slot, content, path, message, message_size);
}

const PatternEntry *knowledge_snapshot_pattern(const KnowledgeSnapshot *snapshot, const char *id) {
    const Slot *slot = knowledge_find_slot(snapshot, id);
    return slot != NULL && slot->has_pattern ? &slot->pattern : NULL;
}

const PatternEntry *knowledge_snapshot_groove(const KnowledgeSnapshot *snapshot, const char *id) {
    const PatternEntry *entry = knowledge_snapshot_pattern(snapshot, id);
    return entry != NULL && entry->kind == PATTERN_KIND_GROOVE ? entry : NULL;
}

size_t knowledge_snapshot_pattern_count(const KnowledgeSnapshot *snapshot) {
    size_t count = 0;
    for (size_t i = 0; snapshot != NULL && i < snapshot->count; i++) {
        count += snapshot->slots[i].has_pattern ? 1 : 0;
    }
    return count;
}

const PatternEntry *knowledge_snapshot_pattern_at(const KnowledgeSnapshot *snapshot, size_t index) {
    for (size_t i = 0; snapshot != NULL && i < snapshot->count; i++) {
        if (snapshot->slots[i].has_pattern && index-- == 0) {
            return &snapshot->slots[i].pattern;
        }
    }
    return NULL;
}
