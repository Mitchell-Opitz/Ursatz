# The tests are white-box: they see the internal headers and the libraries the sources use.
link_libraries(ursatz_composer_internal)

# The shared knowledge helper the tests' own support header includes (tests/support/ursatz_test_knowledge.h).
include_directories(${CMAKE_SOURCE_DIR}/tests/support)

add_compile_options(-Wall -Wextra -Wpedantic)

# Helpers the tests share (tests/support).
ursatz_test_library(composer_test_support SOURCES support/test_support.c support/test_composer.c support/test_oracles.c support/test_blueprint_check.c
    support/voice_hear.c LIBS ursatz_composer_engine ursatz_test_support cjson INCLUDES ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(composer_test_support PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)

ursatz_test(test_smoke LIBS ursatz_composer_engine)

# The Composer's knowledge context and key words (docs/api.md): the keys it writes are of materials of the snapshot.
ursatz_test(composer_materials SOURCES test_composer_materials.c LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)

# The formats the Composer reads migrate (R-597): requests with "mode" and with "material", plans of formats 1 to 3, relation-named key spans.
ursatz_test(request_migration SOURCES test_request_migration.c LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test(test_piece_plan_sentence LIBS ursatz_composer_engine)

# The sustain pedal and the hands of a rendered piano part (R-832): the theme and ternary fixtures in fixtures/keyboard.
ursatz_test(test_keyboard_render LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test(test_composer_movement LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots" INCLUDES ${PROJECT_SOURCE_DIR}/src VALGRIND)

ursatz_test(test_plan_note_ids LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" INCLUDES ${PROJECT_SOURCE_DIR}/src VALGRIND)

ursatz_test(test_plan_clone LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots" INCLUDES ${PROJECT_SOURCE_DIR}/src VALGRIND)

ursatz_test(test_plan_json LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    PLAN_FIXTURE_DIR="${CMAKE_SOURCE_DIR}/library/plan/tests/fixtures"
    COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots"
    PROPERTIES FIXTURES_SETUP plan_files_written RESOURCE_LOCK plan_json_files)

# test_plan_json and its valgrind run write the plan files in the build directory that test_plan_schema reads, so they
# share a lock. The valgrind run does not set up the fixture: a test that requires a fixture pulls in its setup tests,
# and the fast set must not run a valgrind test.
if(URSATZ_VALGRIND)
    ursatz_test(test_plan_json_valgrind COMMAND ${URSATZ_VALGRIND} ${URSATZ_VALGRIND_ARGS} $<TARGET_FILE:test_plan_json>
        LABELS slow valgrind PROPERTIES RESOURCE_LOCK plan_json_files)
endif()
# The schema tests need python3 with jsonschema (cmake/UrsatzTools.cmake).
if(URSATZ_JSONSCHEMA_PYTHON)
    ursatz_test(test_plan_schema COMMAND ${CMAKE_COMMAND} -DPYTHON=${URSATZ_JSONSCHEMA_PYTHON}
                     -DVALIDATOR=${CMAKE_SOURCE_DIR}/tests/support/validate_schema.py
                     -DSCHEMA=${CMAKE_SOURCE_DIR}/library/plan/schema/plan.v6.schema.json
                     -DFRAGMENT=${CMAKE_SOURCE_DIR}/library/plan/schema/section.schema.json
                     -DSNAPSHOT_DIR=${CMAKE_CURRENT_SOURCE_DIR}/snapshots -DWRITTEN_DIR=${CMAKE_CURRENT_BINARY_DIR}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/validate_plan_schema.cmake
        LABELS schema
        PROPERTIES FIXTURES_REQUIRED plan_files_written RESOURCE_LOCK plan_json_files)
endif()

# Every built-in form validates against the form schema, which references the section fragment of the plan group.
if(URSATZ_JSONSCHEMA_PYTHON)
    ursatz_test(test_form_schema COMMAND ${CMAKE_COMMAND} -DPYTHON=${URSATZ_JSONSCHEMA_PYTHON}
                     -DVALIDATOR=${CMAKE_SOURCE_DIR}/tests/support/validate_schema.py
                     -DSCHEMA=${PROJECT_SOURCE_DIR}/schema/form.v2.schema.json
                     -DFRAGMENT=${CMAKE_SOURCE_DIR}/library/plan/schema/section.schema.json
                     -DFORMS_DIR=${PROJECT_SOURCE_DIR}/forms
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/validate_form_schema.cmake
        LABELS schema)
endif()

# Every built-in preset validates against the preset schema, which references the preferences schema (R-754).
if(URSATZ_JSONSCHEMA_PYTHON)
    ursatz_test(test_preset_schema COMMAND ${CMAKE_COMMAND} -DPYTHON=${URSATZ_JSONSCHEMA_PYTHON}
                     -DVALIDATOR=${CMAKE_SOURCE_DIR}/tests/support/validate_schema.py
                     -DSCHEMA=${PROJECT_SOURCE_DIR}/schema/preset.schema.json
                     -DPREFERENCES=${PROJECT_SOURCE_DIR}/schema/api/preferences.schema.json
                     -DPRESETS_DIR=${PROJECT_SOURCE_DIR}/presets
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/validate_preset_schema.cmake
        LABELS schema)
endif()

ursatz_test(test_render_plan LIBS ursatz_composer_engine composer_test_support DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>")
add_dependencies(test_render_plan ursatz)

ursatz_test(test_fill_loop LIBS ursatz_composer_engine composer_test_support)
# The registrations and the checkers of the operators the stages hand the fill loop.
ursatz_test(test_operator_hooks LIBS ursatz_composer_engine composer_test_support)

ursatz_test(test_candidate LIBS ursatz_composer_engine)

ursatz_test(test_generation_record LIBS ursatz_composer_engine)


ursatz_test(test_harmony_phrase LIBS ursatz_composer_engine)

ursatz_test(test_harmony_roman LIBS ursatz_composer_engine composer_test_support)

ursatz_test(test_modal_harmony LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test(test_modal_mixture LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_color_chords LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_blueprint_chords LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_modal_compose LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# The sweep of the five church modes: 20 themes of a sentence and of a period in each, a theme takes seconds, so one slow test for each mode
# (about 5 minutes alone); its smoke (seed 500 in two batches) runs every PR.
ursatz_test_executable(test_modal_sweep SOURCES test_modal_sweep.c LIBS ursatz_composer_engine composer_test_support cjson
    INCLUDES ${PROJECT_SOURCE_DIR}/src DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
foreach(mode dorian mixolydian lydian phrygian locrian)
    ursatz_test(test_modal_sweep_${mode} TARGET test_modal_sweep ARGS ${mode} LABELS slow)
endforeach()
ursatz_test(test_modal_sweep_smoke TARGET test_modal_sweep ARGS smoke)

# Slow: 33 s alone (2026-11-24); its smoke runs every PR.
ursatz_test(test_modal_color LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
ursatz_test(test_modal_color_smoke TARGET test_modal_color ARGS smoke)

ursatz_test(test_harmony_embellish LIBS ursatz_composer_engine composer_test_support)

ursatz_test(test_harmony_bass LIBS ursatz_composer_engine composer_test_support)

ursatz_test(test_harmony_schema LIBS ursatz_composer_engine composer_test_support)

ursatz_test(test_harmony_lookups LIBS ursatz_composer_engine)

ursatz_test(test_progression_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>")
add_dependencies(test_progression_cli ursatz)

ursatz_test(test_motive LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# The motive tones: the base harmony, the tones constraint, the bar limit, the tone names and the chord numerals.
ursatz_test(test_motive_tones LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# The events of a blueprint and the blueprint motive (R-746).
ursatz_test(test_motive_blueprint LIBS ursatz_composer_engine composer_test_support)

ursatz_test(test_motive_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_dependencies(test_motive_cli ursatz)

ursatz_test(test_motive_meter LIBS ursatz_composer_engine cjson INCLUDES ${PROJECT_SOURCE_DIR}/src VALGRIND)

ursatz_test(test_motive_segments LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test(test_motive_develop LIBS ursatz_composer_engine composer_test_support)

ursatz_test(test_develop_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_dependencies(test_develop_cli ursatz)

ursatz_test(test_melody_fill LIBS ursatz_composer_engine composer_test_support LABELS slow)
ursatz_test(test_melody_fill_smoke TARGET test_melody_fill ARGS smoke)

ursatz_test(test_preferences LIBS ursatz_composer_engine cjson composer_test_support)
ursatz_test(test_critic_rules LIBS ursatz_composer_engine cjson composer_test_support)

ursatz_test(test_melody_preferences LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
ursatz_test(test_melody_preferences_smoke TARGET test_melody_preferences ARGS smoke)

ursatz_test(test_motif_variety LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test(test_melody_overrides LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_motif_preferences LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
ursatz_test(test_motif_preferences_smoke TARGET test_motif_preferences ARGS smoke)

ursatz_test(test_form_hear LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# The readings a hearing makes of a span (R-633).
ursatz_test(test_hearing_reading LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_harmony_prolong LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)

# Slow: about 12 s at -j4 (2026-11-21); its smoke runs every PR.
ursatz_test(test_grow_sentence LIBS ursatz_composer_engine composer_test_support LABELS slow)
# Seed 1 alone, in every scenario and size, with every check of one seed (B11 of P56).
ursatz_test(test_grow_sentence_smoke TARGET test_grow_sentence ARGS smoke)

# A sentence ending in a half cadence in a minor key grows (P44 B6, R-418): 12 runs.
ursatz_test(test_grow_half_cadence LIBS ursatz_composer_engine)

# The share of grown sentences standard-form hears as a sentence is below 100% (measured, with the cause, in docs/grow.md):
# the test holds it to the baseline table in its source and prints the target (R-698).
ursatz_test(test_grow_sentence_heard LIBS ursatz_composer_engine composer_test_support)
ursatz_test(test_theme_shape LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src)
ursatz_test(test_theme_shape_entries LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)
ursatz_test(test_grow_layout LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src)
ursatz_test_executable(test_grow_uneven LIBS ursatz_composer_engine composer_test_support)
# The fast case: seed 1 of each construction, the refusals and the plan round trip. The slow case grows seeds 1 to 10.
ursatz_test(test_grow_uneven_fast TARGET test_grow_uneven ARGS fast)
ursatz_test(test_grow_uneven TARGET test_grow_uneven LABELS slow)
ursatz_test(test_grow_construction LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)
ursatz_test_executable(test_grow_extensions LIBS ursatz_composer_engine composer_test_support
    INCLUDES ${PROJECT_SOURCE_DIR}/src)
# The fast case: seed 1 of each theme, the layouts and the refusals. The slow case grows seeds 1 to 10.
ursatz_test(test_grow_extensions_fast TARGET test_grow_extensions ARGS fast)
ursatz_test(test_grow_extensions TARGET test_grow_extensions LABELS slow)
ursatz_test_executable(test_grow_period LIBS ursatz_composer_engine composer_test_support)
# One test for each of the nine pairings of a beginning and an ending (the order of SectionBeginning and SectionEnding).
set(GROW_BEGINNINGS presentation antecedent compound_basic_idea)
set(GROW_ENDINGS continuation consequent cadential)
foreach(beginning RANGE 2)
    foreach(ending RANGE 2)
        list(GET GROW_BEGINNINGS ${beginning} beginning_name)
        list(GET GROW_ENDINGS ${ending} ending_name)
        # Each pairing writes its plans and heard.txt in its own folder; test_grow_period_heard reads them.
        file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/grow_period_${beginning_name}_${ending_name})
        ursatz_test(test_grow_period_${beginning_name}_${ending_name} TARGET test_grow_period
            ARGS ${beginning} ${ending}
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/grow_period_${beginning_name}_${ending_name}
            PROPERTIES FIXTURES_SETUP grow_period_${beginning_name}_${ending_name})
    endforeach()
endforeach()
ursatz_test_executable(test_grow_period_heard LIBS ursatz_composer_engine composer_test_support)
foreach(beginning RANGE 2)
    foreach(ending RANGE 2)
        list(GET GROW_BEGINNINGS ${beginning} beginning_name)
        list(GET GROW_ENDINGS ${ending} ending_name)
        # A presentation and a continuation is the sentence, heard by test_grow_sentence_heard.
        if(NOT (beginning EQUAL 0 AND ending EQUAL 0))
            # No pairing is heard as itself in every run (measured, with the causes, in docs/grow.md): each test holds the
            # shares to the baseline table in its source and prints the target (R-698).
            ursatz_test(test_grow_period_heard_${beginning_name}_${ending_name} TARGET test_grow_period_heard
                ARGS ${beginning} ${ending}
                WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/grow_period_${beginning_name}_${ending_name}
                PROPERTIES FIXTURES_REQUIRED grow_period_${beginning_name}_${ending_name})
        endif()
    endforeach()
endforeach()

# Slow: about 17 s at -j4 (2026-11-21).
ursatz_test(test_grow_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
add_dependencies(test_grow_cli ursatz)

ursatz_test(test_connect_move LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test(test_accompaniment LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test_executable(test_grow_accompaniment LIBS ursatz_composer_engine composer_test_support
    INCLUDES ${PROJECT_SOURCE_DIR}/src)
# Slow: about 9 s at -j4 (2026-11-21); its smoke runs every PR.
ursatz_test(test_grow_accompaniment TARGET test_grow_accompaniment LABELS slow)
# Seed 1 alone, with every check of one theme (B11 of P56).
ursatz_test(test_grow_accompaniment_smoke TARGET test_grow_accompaniment ARGS smoke)
# standard-texture does not hear every grown theme as melody and accompaniment in every measure (measured, with the cause,
# in docs/accompaniment.md): the test holds the share to the baseline in its source and prints the target (R-698).
ursatz_test(test_grow_accompaniment_heard TARGET test_grow_accompaniment ARGS heard)

# The accompaniment of block, arpeggiated, alberti and oom-pah as `229c40f` wrote it (P69b B3): 45 themes by hash. Slow (composes all 45); its
# smoke composes four and runs every PR.
ursatz_test(test_accompaniment_patterns LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
ursatz_test(test_accompaniment_patterns_smoke TARGET test_accompaniment_patterns ARGS smoke)
ursatz_test(test_accompaniment_patterns_smoke_b TARGET test_accompaniment_patterns ARGS smoke-b)
# The planed chords (R-763): a plan of four chords with the planed pattern; the first block's order and register carry through.
ursatz_test(test_accompaniment_planed TARGET test_accompaniment_patterns ARGS planed)

ursatz_test(test_voicing LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)
# Extracted accompaniments under themes (P73 B10, R-793): the Field left hand and the Mega Man bass as accompaniment entries; 10 composes. Slow.
ursatz_test(test_extracted_accompaniment LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
# texture.waive (P73 B9): the voicing checks that can be skipped; nothing waived voices as before.
ursatz_test(test_voicing_waive LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test_executable(test_voicing_heard LIBS ursatz_composer_engine composer_test_support)
ursatz_test(test_voicing_heard_chorale TARGET test_voicing_heard ARGS chorale)
# The voice leading of grown themes is not heard as clean in every run (measured, with the causes, in docs/voicing.md): the
# voicing test holds the counts to the baseline in its source and prints the target (R-698). The chorale test heard all 30
# themes clean once the shaping preferences (P16 B4) changed the chords chosen, and keeps its rule.
ursatz_test(test_voicing_heard_voicing TARGET test_voicing_heard ARGS voicing)

ursatz_test_executable(test_counterpoint LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src)
foreach(species 1 2 3 4)
    set(labels)
    # Species 3 is slow: about 19 s at -j4 (2026-11-21).
    if(species EQUAL 3)
        set(labels slow)
    endif()
    ursatz_test(test_counterpoint_species_${species} TARGET test_counterpoint ARGS ${species} LABELS ${labels})
endforeach()
# Species 3 on seed 1 alone (B11 of P56).
ursatz_test(test_counterpoint_species_3_smoke TARGET test_counterpoint ARGS 3 smoke)
ursatz_test(test_counterpoint_not_applicable TARGET test_counterpoint ARGS na)

ursatz_test(test_counterpoint_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_dependencies(test_counterpoint_cli ursatz)

ursatz_test(test_motive_invent LIBS ursatz_composer_engine)

ursatz_test_executable(test_form_templates LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# Four tests for each template: the plan's structure, a quick compose run, the compose sweep, and the share heard as
# requested.
set(FORM_TEMPLATES binary rounded-binary ternary variations loop layered minuet trio scherzo figured-variations main-and-subordinate andante-aba andante-abab small-rondo-ababa small-rondo-abaca large-rondo sonata-rondo sonatina sonatina-tonic-major)
foreach(template ${FORM_TEMPLATES})
    ursatz_test(test_form_templates_${template} TARGET test_form_templates ARGS structure ${template})
    ursatz_test(test_form_templates_${template}_smoke TARGET test_form_templates ARGS smoke ${template})
    # The sweeps take minutes: label them "slow", so CI can leave them out (ctest -LE slow) and a full ctest run
    # before a push keeps them. They fail when a count falls below its baseline (tests/test_form_templates.c).
    ursatz_test(test_form_templates_${template}_compose TARGET test_form_templates ARGS compose ${template} LABELS slow)
    ursatz_test(test_form_templates_${template}_heard TARGET test_form_templates ARGS heard ${template} LABELS slow)
endforeach()

ursatz_test_executable(test_form_plans LIBS ursatz_composer_engine composer_test_support cjson
    INCLUDES ${PROJECT_SOURCE_DIR}/src DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# Every template at every size: its plan's hash against tests/fixtures/forms/template-plans.txt (R-417).
ursatz_test(test_form_plans_templates TARGET test_form_plans LABELS golden)
# The loop plan of each piece request in tests/fixtures/piece against tests/fixtures/forms/piece-plans.txt (R-417).
ursatz_test(test_form_plans_pieces TARGET test_form_plans ARGS pieces LABELS golden)

ursatz_test_executable(test_form_spec LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# The form documents: the reader, its refusals, the six built-in forms and their sizes.
ursatz_test(test_form_spec TARGET test_form_spec)
# A form added as a document alone composes (tests/fixtures/forms/bar-form.json).
ursatz_test(test_form_spec_custom TARGET test_form_spec ARGS custom)
# A form that lists its meters builds in one of them and is refused in another (tests/fixtures/forms/meter-form.json).
ursatz_test(test_form_spec_meters TARGET test_form_spec ARGS meters)
# A form with a dominant pedal in its B composes with B's first half on the dominant (tests/fixtures/forms/pedal-form.json).
ursatz_test(test_form_spec_pedal TARGET test_form_spec ARGS pedal)
# A form whose B leads into A return (held, then filled against it) composes, and the connective is written in most seeds
# (tests/fixtures/forms/lead-form.json).
ursatz_test(test_form_spec_leads TARGET test_form_spec ARGS leads)
# A form that always modulates plans its key lane away from home whatever the request says, and composes
# (tests/fixtures/forms/modulating-form.json).
ursatz_test(test_form_spec_modulates TARGET test_form_spec ARGS modulates)

ursatz_test_executable(test_piece_perform LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# A composed piece performed in order (R-485): tests/fixtures/forms/repeat-form.json, repeats written out in place.
ursatz_test(test_piece_perform TARGET test_piece_perform)
# A compound form (R-485): tests/fixtures/forms/parts-form.json, its parts composed on their own and performed in order.
ursatz_test(test_piece_perform_parts TARGET test_piece_perform ARGS parts)
# A part with its own bars (R-495): tests/fixtures/forms/part-bars-form.json at sizes 24 and 12, its Trio always 12 bars.
ursatz_test(test_piece_perform_part_bars TARGET test_piece_perform ARGS part-bars)

ursatz_test_executable(test_piece_keys LIBS ursatz_composer_engine composer_test_support)
# The plans and a quick compose run, and for each template the compose sweep (seeds 1 to 10, C major and A minor).
ursatz_test(test_piece_keys_plan TARGET test_piece_keys ARGS plan)
ursatz_test(test_piece_keys_smoke TARGET test_piece_keys ARGS smoke)
# Slow: about 15 s at -j4 (2026-11-21); its smoke runs every PR.
ursatz_test(test_piece_keys_tonic_major TARGET test_piece_keys ARGS tonic-major LABELS slow)
# Seed 1 alone in A minor and C major (B11 of P56).
ursatz_test(test_piece_keys_tonic_major_smoke TARGET test_piece_keys ARGS tonic-major smoke)
foreach(template ${FORM_TEMPLATES})
    # The sweeps are slow: CI leaves them out (ctest -LE slow).
    ursatz_test(test_piece_keys_${template} TARGET test_piece_keys ARGS compose ${template} LABELS slow)
endforeach()
# Every completed run passes every check, and every template completes all 20 runs since P44 B6 (a half-cadence
# continuation or free phrase in a minor key gets chords, and a key change inside a section is heard in its new key,
# R-418; docs/piece.md has the measured shares).

ursatz_test_executable(test_piece_structure LIBS ursatz_composer_engine composer_test_support
    INCLUDES ${PROJECT_SOURCE_DIR}/src)
# The checks and the plans, then the composed runs (seeds 1 to 10 each): a structure, a pickup, free phrases, the transition and the coda.
foreach(mode checks plan compose pickup free minor_half_free functions)
    ursatz_test(test_piece_structure_${mode} TARGET test_piece_structure ARGS ${mode})
endforeach()

# Theme and progression fills (R-170). The theme plan comes from the theme command, run as a process in a directory of its own.
ursatz_test_executable(test_piece_fills LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_dependencies(test_piece_fills ursatz)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/piece_fills)
foreach(mode fixture theme refused progression partial)
    # Every mode writes piece_fills_theme.json and piece_fills_out.txt in the one directory.
    ursatz_test(test_piece_fills_${mode} TARGET test_piece_fills ARGS ${mode}
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/piece_fills PROPERTIES RESOURCE_LOCK piece_fills)
endforeach()

# The loop seam (R-171): the seam rules on hand-made plans, then the composed sweep (seeds 1 to 20).
ursatz_test_executable(test_loop_seam LIBS ursatz_composer_engine)
foreach(mode rules sweep)
    ursatz_test(test_loop_seam_${mode} TARGET test_loop_seam ARGS ${mode})
endforeach()

ursatz_test_executable(test_form_return LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# Returning sections (form_return.h): the smoke test is quick; the others compose a few pieces each.
# Slow at -j4 (2026-11-21): reregister about 10 s, embellish 14 s, setting 36 s and home 35 s (R-524: four rows of 10 seeds, tried again from the next
# seeds, in about 1 s a try); the smoke runs every PR.
set(SLOW_RETURN_MODES embellish setting reregister home)
foreach(mode smoke exact ornament reharmonize varied embellish setting reregister home)
    set(labels)
    if(mode IN_LIST SLOW_RETURN_MODES)
        set(labels slow)
    endif()
    ursatz_test(test_form_return_${mode} TARGET test_form_return ARGS ${mode} LABELS ${labels})
endforeach()

ursatz_test_executable(test_form_figure LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# The figurate return (form_figure.h): the smoke test is quick; the sweep composes 50 pieces.
# Slow at -j4 (2026-11-21): the sweep about 11 s and the parallel case 8 s; the smoke runs every PR.
foreach(mode smoke sweep parallel)
    set(labels)
    if(NOT mode STREQUAL "smoke")
        set(labels slow)
    endif()
    ursatz_test(test_form_figure_${mode} TARGET test_form_figure ARGS ${mode} LABELS ${labels})
endforeach()

ursatz_test_executable(test_return_heard LIBS ursatz_composer_engine composer_test_support)
# The returns heard in composed pieces: the smoke test is quick; the sweep fails when a share falls below its baseline.
ursatz_test(test_return_heard_smoke TARGET test_return_heard ARGS smoke)
# The heard run is slow: about 8 s at -j4 (2026-11-21); its smoke runs every PR.
ursatz_test(test_return_heard_heard TARGET test_return_heard ARGS heard LABELS slow)

# Slow: about 12 s at -j4 (2026-11-21).
ursatz_test(test_plan_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
add_dependencies(test_plan_cli ursatz)

# Chords given at exact onsets (given.h plan_give_chords).
ursatz_test(test_given_chords LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src)
# Given chords on beats and half beats, up to four a bar (R-761): the measured requests as processes of the theme command (about
# 10 s with the processes run at once), and the reading grid of a span.
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/beat_chords)
ursatz_test(beat_chords SOURCES test_beat_chords.c LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>" INCLUDES ${PROJECT_SOURCE_DIR}/src
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/beat_chords)
add_dependencies(test_beat_chords ursatz)
# The regions and the given harmony of piece.h, and its name tables and basic idea.
ursatz_test(test_piece_regions LIBS ursatz_composer_engine composer_test_support)

ursatz_test_executable(test_middle_out LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src)
# Given material (given.h): the placing calls and a quick run are quick; the sweeps (seeds 1 to 10) fail when a share
# falls below its baseline (tests/test_middle_out.c, docs/middle-out.md).
ursatz_test(test_middle_out_give TARGET test_middle_out ARGS give)
ursatz_test(test_middle_out_smoke TARGET test_middle_out ARGS smoke)
ursatz_test(test_middle_out_partial TARGET test_middle_out ARGS partial)
foreach(scenario melody progression bass)
    ursatz_test(test_middle_out_${scenario} TARGET test_middle_out ARGS ${scenario})
endforeach()

# Locking and regenerating (docs/regenerate.md). Each mode is one ctest entry; the cli mode runs the commands as
# processes.
ursatz_test_executable(test_regenerate LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>")
add_dependencies(test_regenerate ursatz)
foreach(mode remove lock dependents section scope scope-config returns lanes locked determinism cli)
    ursatz_test(test_regenerate_${mode} TARGET test_regenerate ARGS ${mode})
endforeach()
# Memory errors only: every analyzer_hear leaks in the Analyzer's make_kernel_window (analysis_motive.c), not here.
if(URSATZ_VALGRIND)
    ursatz_test(test_regenerate_scope_valgrind
        COMMAND ${URSATZ_VALGRIND} --error-exitcode=1 --leak-check=no $<TARGET_FILE:test_regenerate> scope
        LABELS slow valgrind)
    ursatz_test(test_regenerate_scope_config_valgrind
        COMMAND ${URSATZ_VALGRIND} --error-exitcode=1 --leak-check=no $<TARGET_FILE:test_regenerate> scope-config
        LABELS slow valgrind)
endif()

# Variations and harmonizations (docs/regenerate.md). Each mode is one ctest entry; the sweep is slow and CI leaves it
# out (ctest -LE slow), its smoke test is the sweep on seeds 1 and 2. The cli test runs the commands as processes.
ursatz_test_executable(test_variations LIBS ursatz_composer_engine composer_test_support)
foreach(mode distinct refused harmonize sweep_smoke sweep)
    set(labels)
    if(mode STREQUAL "sweep")
        set(labels slow)
    endif()
    ursatz_test(test_variations_${mode} TARGET test_variations ARGS ${mode} LABELS ${labels})
endforeach()
ursatz_test(test_variations_cli COMMAND ${CMAKE_COMMAND} -DCOMPOSER=$<TARGET_FILE:ursatz> -DWORK=${CMAKE_CURRENT_BINARY_DIR}/variations_cli
                     -DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_variations.cmake)

# The listen command (cli/docs/cli-listen.md): batches of motifs and themes with settings. The motifs case runs the motifs and
# settings sections, the themes case the themes from a generated motif, a motif file and triplets, the theme_settings case the themes with
# settings and the style file, the blueprint case --blueprint (R-747). The slow case runs every section and also makes a style model
# from the sonatina folder with the Analyzer (about 53 s at -j1 in a Debug build, 2026-11-21). The fast cases: motifs 0.2 s, themes 8 s, theme_settings 13 s
# and overrides 12 s (kept in the fast set with their times).
foreach(case motifs themes theme_settings overrides plans theme_variety blueprint heard heard_themes style_folder)
    set(folder OFF)
    set(labels)
    set(limit 300)
    if(case STREQUAL "style_folder")
        set(folder ON)
        set(labels slow)
    elseif(case STREQUAL "heard_themes")
        set(labels slow)
        set(limit 900)
    endif()
    ursatz_test(test_listen_cli_${case}
        COMMAND ${CMAKE_COMMAND} -DCOMPOSER=$<TARGET_FILE:ursatz> -DANALYZER=$<TARGET_FILE:ursatz>
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/listen_cli_${case} -DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures
                -DSTYLE_FOLDER=${folder} -DCASE=${case} -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_listen.cmake
        LABELS ${labels} TIMEOUT ${limit})
endforeach()

# The DAW-friendly export (docs/export.md): names, markers and tempo in the MIDI file, tempo in the MusicXML.
ursatz_test(test_export_daw LIBS ursatz_composer_engine)
ursatz_test(test_export_cli COMMAND ${CMAKE_COMMAND} -DCOMPOSER=$<TARGET_FILE:ursatz> -DWORK=${CMAKE_CURRENT_BINARY_DIR}/export_cli
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_export.cmake)

# The JSON snapshot comparison ignores member order and indentation and fails on a changed value.
ursatz_test(test_cli_snapshot_compare COMMAND ${CMAKE_COMMAND} -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli_snapshot_compare
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_snapshot_compare.cmake)

# Seeded CLI output against tests/snapshots; URSATZ_UPDATE_GOLDENS=1 (cmake --build build --target update-goldens)
# recaptures them.
# Comparing runs only the CLI front end (cli_snapshots.cmake): about 5 s of CPU, so it is in the fast set.
ursatz_test(test_cli_snapshots COMMAND ${CMAKE_COMMAND} -DCOMPOSER=$<TARGET_FILE:ursatz> -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli_snapshots
                 -DSNAPSHOTS=${CMAKE_CURRENT_SOURCE_DIR}/snapshots -DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_snapshots.cmake
    LABELS golden)

ursatz_test_executable(test_analyzer_check LIBS ursatz_composer_engine composer_test_support)
# The Analyzer check (docs/analyzer-check.md): the modes are quick except the sweep, which CI leaves out (ctest -LE slow);
# its smoke test is the sweep on one seed.
foreach(mode contradiction default smoke same candidates piece)
    ursatz_test(test_analyzer_check_${mode} TARGET test_analyzer_check ARGS ${mode})
endforeach()
ursatz_test(test_analyzer_check_planned TARGET test_analyzer_check ARGS planned LABELS slow)

ursatz_test_executable(test_explain LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_STYLE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/styles")
add_dependencies(test_explain ursatz)
# The explanation of a run (docs/explain.md); every mode is quick.
foreach(mode choices rejections same cli)
    ursatz_test(test_explain_${mode} TARGET test_explain ARGS ${mode})
endforeach()

ursatz_test_executable(test_style LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    COMPOSER_STYLE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/styles")
add_dependencies(test_style ursatz)
# Styles (docs/style.md): the sweep is slow and CI leaves it out (ctest -LE slow); its smoke test is the sweep on seeds 1 and 2.
foreach(mode labels same motives labels-motive prefer without measure smoke cli)
    ursatz_test(test_style_${mode} TARGET test_style ARGS ${mode})
endforeach()
# brief runs the command line in a directory of its own, as cli does in the build's, and the two can run together.
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/style_brief)
ursatz_test(test_style_brief TARGET test_style ARGS brief WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/style_brief)
ursatz_test(test_style_distance TARGET test_style ARGS distance LABELS slow)

ursatz_test_executable(test_style_blend LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    COMPOSER_STYLE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures/styles")
add_dependencies(test_style_blend ursatz)
# Style blending (docs/style.md): the sweep is slow and CI leaves it out (ctest -LE slow); its smoke test is the sweep on seeds 1 and 2.
foreach(mode statistics labels form smoke cli)
    ursatz_test(test_style_blend_${mode} TARGET test_style_blend ARGS ${mode})
endforeach()
ursatz_test(test_style_blend_harmony TARGET test_style_blend ARGS harmony LABELS slow)

# Seeding from a corpus moved to the root tests (tests/CMakeLists.txt): the Analyzer finds the passages and the Composer seeds from
# them given inline (R-619), so the test links both apps.

ursatz_test(test_variant_registry LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/../library)

# The small lookups of the headers: name tables, round trips of names, default parameters and pitch names.
ursatz_test(test_composer_lookups LIBS ursatz_composer_engine composer_test_support)

# Slow: about 26 s at -j4 (2026-11-21); its smoke runs every PR.
ursatz_test(test_variants_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
add_dependencies(test_variants_cli ursatz)
# Every test but test_distance (24.5 s of the 27 s).
ursatz_test(test_variants_cli_smoke TARGET test_variants_cli ARGS smoke)

ursatz_test(test_motive_random LIBS ursatz_composer_engine cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_motive_random_segments LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test(test_random_motive_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_dependencies(test_random_motive_cli ursatz)

# Recognizing variants (cli/docs/cli-recognize.md). The round trip makes every registry row and random chains on four
# fixtures and recognizes each result; it is slow and CI leaves it out (ctest -LE slow). Its smoke test is the same
# check on seeds 1 and 2. The cli test runs the command as a process.
ursatz_test_executable(test_variant_recognize LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src)
ursatz_test(test_variant_recognize TARGET test_variant_recognize LABELS slow)
ursatz_test(test_variant_recognize_smoke TARGET test_variant_recognize ARGS --smoke)

ursatz_test(test_recognize_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_dependencies(test_recognize_cli ursatz)

ursatz_test(test_motive_connect LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_SOURCE_DIR}/../library)

ursatz_test(test_shaping LIBS ursatz_composer_engine INCLUDES ${PROJECT_SOURCE_DIR}/src)

# The theme command (cli/docs/cli-theme.md): slot motives, a pool of saved forms and a brief, run as a process. It writes its files
# in a directory of its own, so it can run beside the other command tests.
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/theme_cli)
# Slow: about 16 s at -j4 (2026-11-21).
ursatz_test(test_theme_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/theme_cli)
add_dependencies(test_theme_cli ursatz)

# The piece command (cli/docs/cli-piece.md): the loop and the ending version of a looping game track, run as a process. It writes
# its files in a directory of its own, so it can run beside the other command tests.
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/piece_cli)
ursatz_test(test_piece_cli LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/piece_cli)
add_dependencies(test_piece_cli ursatz)

ursatz_test(test_harmony_beats LIBS ursatz_composer_engine composer_test_support)

ursatz_test(test_melody_beats LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)

# The melody stage over a blueprint: rhythm-only motives, anchors, events and the climax (R-746).
ursatz_test(test_melody_blueprint LIBS ursatz_composer_engine composer_test_support)

# The Composer API (docs/api.md): the core entries, and progress and cancel through the library loops.
ursatz_test(test_api_core LIBS ursatz_composer_engine composer_test_support
    DEFINITIONS COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_core_files)

ursatz_test(test_api_motive LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_motive_files)

ursatz_test(test_api_variants LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_variants_files)

ursatz_test(test_api_combine LIBS ursatz_composer_engine composer_test_support cjson
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} VALGRIND
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_combine_files)

find_package(Threads REQUIRED)
ursatz_test_executable(test_api_theme LIBS ursatz_composer_engine composer_test_support cjson Threads::Threads
    DEFINITIONS COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# Two tests of one executable (each theme measures its ideas' fidelity, about 1 s, R-332). Kept in the fast set: test_api_theme is the setup
# of the fixture api_responses_written, which a fast test requires; about 10 s at -j4 (2026-11-21). Splitting what it writes from what it
# checks is not in P66c (R-699).
ursatz_test(test_api_theme TARGET test_api_theme ARGS responses WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_theme_files)
ursatz_test(test_api_theme_runs TARGET test_api_theme ARGS runs WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# Transformation presets in a theme request (R-809): the light half (the cheap presets, the id, the refusals, the null transform) with valgrind, and
# the heavy half (boss-minor on the blueprint generator, sad with its augmentation), about 10 s each at -j4.
ursatz_test(test_theme_transform LIBS ursatz_composer_engine composer_test_support cjson
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} VALGRIND
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_theme_files)
ursatz_test(test_theme_transform_heavy TARGET test_theme_transform ARGS heavy WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_theme_files)

# Theme blueprints (R-743): every refusal with its path, a written period rendered note for note, a skeleton composed on seed 1.
ursatz_test(test_theme_blueprint LIBS ursatz_composer_engine composer_test_support cjson)

# The blueprint generator (P69c B3, R-751, R-752): the drawn blueprints of the four motifs, the preference weights, development blueprint through the
# theme entry and the requests it refuses. It writes a request and a response for test_api_schema.
ursatz_test(test_blueprint_generate LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_theme_files)
ursatz_test(test_blueprint_generate_ranking TARGET test_blueprint_generate ARGS ranking)

# Gate 2 of P69c (R-757): the four motif fixtures as sentences and periods, seeds 1 to 10, no development, through composer_api_theme; the composed count is pinned.
# Slow: see test_blueprint_generator_sweep.c; the smoke test runs seed 1 of two-bar-3-4.
ursatz_test_executable(test_blueprint_generator_sweep LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_blueprint_generator_sweep TARGET test_blueprint_generator_sweep LABELS slow)
ursatz_test(test_blueprint_generator_sweep_smoke TARGET test_blueprint_generator_sweep ARGS fast)

# Gate 2 of P70 (R-770): the harmony lab over seeds 1 to 10, each case pinned at its measured count; see test_harmony_lab_sweep.c. The smoke test runs seed 1 of every case.
ursatz_test_executable(test_harmony_lab_sweep LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_harmony_lab_sweep TARGET test_harmony_lab_sweep LABELS slow)
ursatz_test(test_harmony_lab_sweep_smoke TARGET test_harmony_lab_sweep ARGS fast)

# The presets (P69c B5, R-754): each reads over the defaults, a request's settings layer over a preset's, a theme request names one, an unknown one is refused.
ursatz_test(test_presets LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_theme_files)

# The seeds of a theme request (P73 B1, R-789): seeds 1 to 6 compose six different melodies, a request at the seed a theme names composes it, attempt seeds of neighbours never meet.
# Slow (about 15 s: seven composes); the smoke test runs seeds 1 and 2.
ursatz_test_executable(test_theme_seeds LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src)
ursatz_test(test_theme_seeds TARGET test_theme_seeds LABELS slow)
ursatz_test(test_theme_seeds_smoke TARGET test_theme_seeds ARGS fast)

# Gate 2 of P69b (R-740): the full blueprint of each reference theme in fixtures/references renders the reference's notes on seed 1.
ursatz_test(test_reference_blueprints LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# The reference skeletons on seeds 1 to 10, every fixed item checked in each composed theme. Slow (composes 60 themes); its smoke
# (seed 1 of hand-A and ref-4-hollowknight) runs every PR.
ursatz_test(test_reference_skeletons LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
ursatz_test(test_reference_skeletons_smoke TARGET test_reference_skeletons ARGS smoke)

# The layers of a composed result (R-634): a theme request with "layers" returns the realization and the reading.
ursatz_test(test_api_layers LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_theme_files)

ursatz_test(cli_layers COMMAND ${CMAKE_COMMAND} -DCOMPOSER=$<TARGET_FILE:ursatz> -DWORK=${CMAKE_CURRENT_BINARY_DIR}/cli_layers
                     -DFIXTURES=${CMAKE_CURRENT_SOURCE_DIR}/fixtures -DPYTHON=${URSATZ_JSONSCHEMA_PYTHON}
                     -DVALIDATOR=${CMAKE_SOURCE_DIR}/tests/support/validate_schema.py
                     -DREALIZATION_SCHEMA=${CMAKE_SOURCE_DIR}/library/realization/schema/realization.v1.schema.json
                     -DREADING_SCHEMA=${CMAKE_SOURCE_DIR}/library/reading/schema/reading.v1.schema.json
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_layers.cmake)

ursatz_test(test_api_validate LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

# Per-section controls in a piece request (R-610, R-611): regions, own motives and theme fills of a sized form's overlays, a game loop's
# region, and the refusals. It composes four pieces at one seed each, so it stays in the fast set.
# A section's harmony in a piece request (R-610): the old progression fill as harmony, a schema, chords at bars, and the refusals.
ursatz_test(test_piece_harmony LIBS ursatz_composer_engine composer_test_support cjson
    INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_piece_sections LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# K11 accompaniment entries in piece requests and a section's own accompaniment (R-834): a rounded binary, a ternary overlay, a game loop section, the refusals.
ursatz_test(test_piece_patterns LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test(test_section_blueprints LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# A motif assigned to a section (R-811): a free phrase made from its own motive, and the loop row of a blueprint fill, written for test_api_schema.
ursatz_test(test_section_motifs LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_piece_files)

ursatz_test(test_section_accents LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_connecting_phrases LIBS ursatz_composer_engine composer_test_support cjson)

# Gate 2 of P71 (R-807): the connecting phrase cases and Michelle's tritone transition on seeds 1 to 10, every phrase checked in each piece that composes at its own seed. Slow: see
# test_connecting_phrase_sweep.c; the smoke test runs seed 1 of the knight transition and tritone-chromatic.
ursatz_test_executable(test_connecting_phrase_sweep LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_connecting_phrase_sweep TARGET test_connecting_phrase_sweep LABELS slow)
ursatz_test(test_connecting_phrase_sweep_smoke TARGET test_connecting_phrase_sweep ARGS fast)

# Gate 2 of P74 (R-826): the lines of the four theme cases (fixtures/lines) at seeds 1 to 10, below and above, the drums, the layers and the band, a test for each. Slow: see test_lines_sweep.c; the
# smoke test runs the knight at seed 1 and the band at seed 1.
ursatz_test_executable(test_lines_sweep LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
foreach(part knight hornet waltz compound band)
    ursatz_test(test_lines_sweep_${part} TARGET test_lines_sweep ARGS ${part} LABELS slow TIMEOUT 1800)
endforeach()
ursatz_test(test_lines_sweep_smoke TARGET test_lines_sweep ARGS smoke)

# Gate 2 of P76 (R-851): the lines of the ten game loops of fixtures/loop at seeds 1 to 5, the regenerate of one section with lines, and the passes with every energy, a test for each.
# Slow: see test_loop_sweep.c; the smoke test runs the knight loop with harmony, drums and passes at seed 1.
ursatz_test_executable(test_loop_sweep LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
foreach(part lines regenerate passes)
    ursatz_test(test_loop_sweep_${part} TARGET test_loop_sweep ARGS ${part} LABELS slow TIMEOUT 1800)
endforeach()
ursatz_test(test_loop_sweep_smoke TARGET test_loop_sweep ARGS smoke)

# The lines of a piece (R-840): the knight loop with harmony and drums, layers, sized forms, a regenerate and its refusals.
# It writes a piece request and response (kind piece) for test_api_schema.
ursatz_test(test_piece_lines LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_piece_lines_files)

# The dynamic of a section (R-844): the knight loop at mp and f, the accented notes, the refusal, an overlay of a form with sizes and the vocabulary.
ursatz_test(test_section_dynamics LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# The passes of a game loop (R-845): the knight loop three times, the markers, the drums, the harmony line, the octave, the response, the plan file and the refusals.
ursatz_test(test_loop_passes LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# The energy of a game loop's passes (R-846): the shapes, the intensity of each pass, its weights, the refusals and the vocabulary.
ursatz_test(test_loop_energy LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# Gate 2 of P75 (R-838): the piano playability of pieces and themes: every case composed with keyboard {} and rendered without keyboard, with {fit, chords} and with
# {fit, pattern}, no playability finding after the fit, the melody and bass kept, the notes changed within the floors, the pedal as R-829 says. Slow: see test_piano_sweep.c;
# the smoke test runs the rounded binary and the theme in block chords at seed 1.
ursatz_test_executable(test_piano_sweep LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src)
foreach(part pieces k11 themes)
    ursatz_test(test_piano_sweep_${part} TARGET test_piano_sweep ARGS ${part} LABELS slow TIMEOUT 1800)
endforeach()
ursatz_test(test_piano_sweep_smoke TARGET test_piano_sweep ARGS smoke)

# Gate 2 of P72 (R-814): the four purpose presets (fixtures/presets) on the Knight, the Hornet and the two joined, eight cases on seeds 1 to 10. Slow: see
# test_purpose_presets_sweep.c; the smoke test runs the first case at seed 1.
ursatz_test_executable(test_purpose_presets_sweep LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_purpose_presets_sweep TARGET test_purpose_presets_sweep LABELS slow)
ursatz_test(test_purpose_presets_sweep_smoke TARGET test_purpose_presets_sweep ARGS smoke)

# Gate 2 of P72 (R-814): the Knight and the Hornet joined through composer_api_combine at four places and composed as a theme's basic slot on seeds 1 to 10. Slow: see
# test_combined_motifs_sweep.c; the smoke test runs the first case at seed 1.
ursatz_test_executable(test_combined_motifs_sweep LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src)
ursatz_test(test_combined_motifs_sweep TARGET test_combined_motifs_sweep LABELS slow)
ursatz_test(test_combined_motifs_sweep_smoke TARGET test_combined_motifs_sweep ARGS smoke)

ursatz_test(test_piece_preferences LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_piece_r611 LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# Labeled slow (about 28 s alone, 51 s on the CI runner, 2026-11-22): the setup of the fixture api_responses_written, which the fast tests that
# require it still run first (ctest adds a fixture's setup whatever the label filter). Splitting what it writes from what it checks is not in P66c
# (R-699).
ursatz_test(test_api_piece LIBS ursatz_composer_engine composer_test_support cjson LABELS slow
    DEFINITIONS COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_piece_files)

ursatz_test(test_api_parts LIBS ursatz_composer_engine composer_test_support cjson
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_parts_files)

ursatz_test_executable(test_api_form_families LIBS ursatz_composer_engine composer_test_support cjson)
# The rows of the rondo and sonata forms in the piece document: one test per family, both slow: rondo about 11 s and sonata about 22 s at -j4
# (2026-11-21); the smoke is the first rondo case.
ursatz_test(test_api_rondo TARGET test_api_form_families ARGS rondo LABELS slow
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

ursatz_test(test_api_sonata TARGET test_api_form_families ARGS sonata LABELS slow
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
# The first rondo case alone (small-rondo-ababa in C major).
ursatz_test(test_api_form_families_smoke TARGET test_api_form_families ARGS smoke
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

ursatz_test(test_api_plan_workflow LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_plan_workflow_files)

ursatz_test(test_api_material LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_SNAPSHOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/snapshots"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_material_files)

ursatz_test(test_api_vocabulary LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_vocabulary_files)

ursatz_test(test_api_forms LIBS ursatz_composer_engine composer_test_support cjson
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written)

# The palette entry (R-765): the chords of two modes on one key with the text the Composer reads for each; it writes a request and a response for test_api_schema.
ursatz_test(test_palette LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_palette_files)

# The progression request with a palette (R-766): the sad-then-Dorian-lift plan, the schemas' examples, the cadence, given chords, refusals, the accompaniment;
# it writes a request and a response for test_api_schema.
ursatz_test(test_progression_lab LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_lab_files)

# The arrangement (R-819): the knight theme with the horn band and with parts, the export's part, parts and realization, the refusals. It writes an arranged
# theme request and response and an export response (kinds theme and export) for test_api_schema.
ursatz_test(test_arrangement LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_arrangement_files)

# The keyboard member and the playability report (R-833): the theme and ternary fixtures in fixtures/keyboard, the export of their plan, the refusals. It writes a
# theme and a piece request and response and an export response (kinds theme, piece and export) for test_api_schema.
ursatz_test(test_keyboard LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_keyboard_files)

# The harmony line (R-818, R-820): the knight theme with `lines.harmony`, its breaks and sides, the refusals. It writes a theme request and response (kind theme)
# for test_api_schema.
ursatz_test(test_harmony_line LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_lines_files)

# The counter-melody (R-818, R-821): the knight theme with `lines.counter_melody`, both sides, with the harmony line, the refusals. It writes a theme request and
# response (kind theme) for test_api_schema.
ursatz_test(test_counter_melody LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_counter_files)

# The accompaniment layers (R-822): the knight theme with `lines.layers`, the refusals. It writes a theme request and response (kind theme) for test_api_schema.
ursatz_test(test_lines_layers LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_layers_files)

# The drums (R-823): the knight theme with `lines.drums`, the other meters, the horn band, the refusals. It writes a theme request and response (kind theme) for
# test_api_schema.
ursatz_test(test_drums LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_drums_files)

ursatz_test(test_job_cancel LIBS ursatz_composer_engine composer_test_support)

if(URSATZ_VALGRIND)
    # The valgrind runs do not set up the api_responses_written fixture (see test_plan_json_valgrind).
    foreach(api_test core motive variants vocabulary theme piece plan_workflow material)
        set(api_args)
        if(api_test MATCHES "^(theme|piece|plan_workflow|material)$")
            set(api_args quick)
        endif()
        ursatz_test(test_api_${api_test}_valgrind
            COMMAND ${URSATZ_VALGRIND} ${URSATZ_VALGRIND_ARGS} $<TARGET_FILE:test_api_${api_test}> ${api_args}
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} LABELS slow valgrind
            PROPERTIES RESOURCE_LOCK api_${api_test}_files)
    endforeach()
    # The valgrind run of the harmony line does not set up the fixture either; it shares the lock of the files it writes.
    ursatz_test(test_harmony_line_valgrind COMMAND ${URSATZ_VALGRIND} ${URSATZ_VALGRIND_ARGS} $<TARGET_FILE:test_harmony_line>
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} LABELS slow valgrind PROPERTIES RESOURCE_LOCK api_lines_files)
    ursatz_test(test_counter_melody_valgrind COMMAND ${URSATZ_VALGRIND} ${URSATZ_VALGRIND_ARGS} $<TARGET_FILE:test_counter_melody>
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} LABELS slow valgrind PROPERTIES RESOURCE_LOCK api_counter_files)
    ursatz_test(test_lines_layers_valgrind COMMAND ${URSATZ_VALGRIND} ${URSATZ_VALGRIND_ARGS} $<TARGET_FILE:test_lines_layers>
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} LABELS slow valgrind PROPERTIES RESOURCE_LOCK api_layers_files)
    ursatz_test(test_drums_valgrind COMMAND ${URSATZ_VALGRIND} ${URSATZ_VALGRIND_ARGS} $<TARGET_FILE:test_drums>
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR} LABELS slow valgrind PROPERTIES RESOURCE_LOCK api_drums_files)
    ursatz_test(test_connect_move_valgrind COMMAND ${URSATZ_VALGRIND} ${URSATZ_VALGRIND_ARGS} $<TARGET_FILE:test_connect_move>
        LABELS slow valgrind)
    ursatz_test(test_job_cancel_valgrind
        COMMAND ${URSATZ_VALGRIND} ${URSATZ_VALGRIND_ARGS} $<TARGET_FILE:test_job_cancel> cancel
        LABELS slow valgrind)
endif()

# Each API test writes its requests and responses in the build directory under names no other test uses, and its valgrind run
# writes the same names again, so a test and its valgrind run share a lock (api_<name>_files, set on the tests above).
# test_api_schema reads every one of them, so it takes every lock. Every API test response is validated against
# schema/api/<kind>.schema.json (needs python3 with jsonschema).
if(URSATZ_JSONSCHEMA_PYTHON)
    set(API_FILE_LOCKS api_core_files api_motive_files api_variants_files api_combine_files api_theme_files api_piece_files api_parts_files
        api_plan_workflow_files api_material_files api_vocabulary_files api_critique_files api_palette_files api_lab_files api_arrangement_files api_lines_files api_counter_files api_layers_files api_drums_files api_keyboard_files api_piece_lines_files)
    ursatz_test(test_api_schema COMMAND ${CMAKE_COMMAND} -DPYTHON=${URSATZ_JSONSCHEMA_PYTHON}
                     -DVALIDATOR=${CMAKE_SOURCE_DIR}/tests/support/validate_schema.py
                     -DKINDS=versions,export,motive,variant_operations,variants,recognize,combine,random_motive,theme,piece,piece_variations,plan,fill,lock,regenerate,variations,progression,counterpoint,develop,grow,vocabulary,forms,validate,critique,palette
                     -DSCHEMA_DIR=${PROJECT_SOURCE_DIR}/schema/api -DWRITTEN_DIR=${CMAKE_CURRENT_BINARY_DIR}
                     -DFRAGMENT=${CMAKE_SOURCE_DIR}/library/plan/schema/section.schema.json
                     -DREALIZATION_SCHEMA=${CMAKE_SOURCE_DIR}/library/realization/schema/realization.v1.schema.json
                     -DREADING_SCHEMA=${CMAKE_SOURCE_DIR}/library/reading/schema/reading.v1.schema.json
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/validate_api_schema.cmake
        LABELS schema
        PROPERTIES FIXTURES_REQUIRED api_responses_written)
    # A list of locks cannot pass through PROPERTIES.
    set_tests_properties(test_api_schema PROPERTIES RESOURCE_LOCK "${API_FILE_LOCKS}")
endif()

# A project that adds cJSON, Ursatz and the Analyzer first and the Composer after them, with its command off, builds and runs.
# consumer_build is slow: about 26 s at -j4 on a warm tree (2026-11-21), 169 s of wall time on a cold one.
# consumer_rejects_internals needs its build tree, so it is slow with it.
ursatz_test(consumer_build COMMAND ${CMAKE_CTEST_COMMAND} --build-and-test ${CMAKE_CURRENT_SOURCE_DIR}/consumer ${CMAKE_CURRENT_BINARY_DIR}/consumer
                 --build-generator "${CMAKE_GENERATOR}" --build-target consumer
                 --build-options -DURSATZ_ROOT=${CMAKE_SOURCE_DIR}
                 --test-command ${CMAKE_CURRENT_BINARY_DIR}/consumer/consumer
    LABELS slow
    PROPERTIES RESOURCE_LOCK consumer_build_dir)
# A consumer that links the Composer cannot include any other ursatz_composer/ header or any Ursatz or Analyzer header.
ursatz_test(consumer_rejects_internals COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}/consumer
                 -DTARGETS=reject_composer_header,reject_analyzer_header,reject_library_header
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/consumer_rejects.cmake
    LABELS slow
    PROPERTIES DEPENDS consumer_build RESOURCE_LOCK consumer_build_dir)

ursatz_test(test_grow_motif_realized LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_grow_motive_relaxed LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_grow_whole_motif LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src)

ursatz_test_executable(test_grow_triplets LIBS ursatz_composer_engine composer_test_support cjson
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# Slow: about 102 s at -j4 (2026-11-21) (3 motives, a sentence and a period, seeds 1 to 8); the smoke test is seed 1 of a sentence.
ursatz_test(test_grow_triplets TARGET test_grow_triplets LABELS slow)
ursatz_test(test_grow_triplets_smoke TARGET test_grow_triplets ARGS quick)

ursatz_test(test_grow_repetitions LIBS ursatz_composer_engine composer_test_support)

ursatz_test(test_grow_developed_motives LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_grow_motive_harmony LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

ursatz_test(test_grow_segment_fragments LIBS ursatz_composer_engine cjson composer_test_support)

ursatz_test(test_grow_liquidated_residue LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# The liquidation section (R-494): tests/fixtures/forms/liquidation-form.json composes in four rows of key and meter.
ursatz_test(test_grow_liquidate LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# The parts of larger forms (R-503 to R-509): a 32-bar form composes in eight rows of key and meter, one case per part.
ursatz_test(test_form_parts LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)
# Seed 1 in the first row (C major 4/4) of each case (B11 of P56).
ursatz_test(test_form_parts_smoke TARGET test_form_parts ARGS smoke)

ursatz_test_executable(test_form_families LIBS ursatz_composer_engine)
# The Andante, small, large and sonata rondo forms (R-520): eight rows of key and meter, seeds 1 to 10 each tried up to 16 times; one test
# per form, all slow.
foreach(form andante-aba andante-abab small-rondo-ababa small-rondo-abaca large-rondo sonata-rondo)
    ursatz_test(test_rondo_forms_${form} TARGET test_form_families ARGS ${form} LABELS slow)
    # The first row (C major 4/4), seed 1 (B11 of P56).
    ursatz_test(test_rondo_forms_${form}_smoke TARGET test_form_families ARGS ${form} smoke)
endforeach()

# The sonatina forms (R-523): the same rows and seeds; one test per form, all slow.
foreach(form sonatina sonatina-tonic-major)
    ursatz_test(test_sonata_forms_${form} TARGET test_form_families ARGS ${form} LABELS slow)
endforeach()
# The first row (C major 4/4), seed 1 (B11 of P56); sonatina is stuck at seeds 1 and 2 there, so its smoke starts at seed 3,
# the first seed that composes (the full test accepts a stuck seed and counts it).
# Kept in the fast set: about 11 s at -j4 (2026-11-21).
ursatz_test(test_sonata_forms_sonatina_smoke TARGET test_form_families ARGS sonatina smoke 3)
ursatz_test(test_sonata_forms_sonatina-tonic-major_smoke TARGET test_form_families ARGS sonatina-tonic-major smoke)

ursatz_test(test_grow_development LIBS ursatz_composer_engine cjson composer_test_support)

# Themes whose ideas follow their formal function (P67): the contrast target (B5), the harmony and the surface (B6, B7).
# Slow: about 280 s for seeds 1 to 8 (2026-11-22); test_theme_functions_smoke runs seed 1 of the surface, held cadence and off cases (about 7 s).
ursatz_test_executable(test_theme_functions LIBS ursatz_composer_engine cjson composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_theme_functions TARGET test_theme_functions LABELS slow)
ursatz_test(test_theme_functions_smoke TARGET test_theme_functions ARGS fast)

# The theme quality sweep (gate 2 of R-543, P67): the four harmony fixtures as sentences and periods with every setting on, seeds 1 to 10.
# Slow: about 140 s for seeds 1 to 10 (2026-11-22); test_theme_functions_sweep_smoke runs seed 1 of every case (about 20 s).
ursatz_test_executable(test_theme_functions_sweep LIBS ursatz_composer_engine cjson composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_theme_functions_sweep TARGET test_theme_functions_sweep LABELS slow)
ursatz_test(test_theme_functions_sweep_smoke TARGET test_theme_functions_sweep ARGS fast)

ursatz_test_executable(test_grow_continuation LIBS ursatz_composer_engine composer_test_support cjson
    INCLUDES ${PROJECT_SOURCE_DIR}/src DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# Slow: about 41 s for the cases and 32 s for the compose rates at -j4 (2026-11-21); test_grow_continuation_smoke runs seed 1 of every case and rate.
ursatz_test(test_grow_continuation TARGET test_grow_continuation LABELS slow)
ursatz_test(test_grow_continuation_rates TARGET test_grow_continuation ARGS rates LABELS slow)
ursatz_test(test_grow_continuation_smoke TARGET test_grow_continuation ARGS fast)

ursatz_test_executable(test_grow_contrast LIBS ursatz_composer_engine composer_test_support cjson
    INCLUDES ${PROJECT_SOURCE_DIR}/src DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# Slow: about 67 s at -j4 (2026-11-21); test_grow_contrast_smoke runs seed 1 of every case.
ursatz_test(test_grow_contrast TARGET test_grow_contrast LABELS slow)
ursatz_test(test_grow_contrast_smoke TARGET test_grow_contrast ARGS fast)

ursatz_test_executable(test_grow_compose_rates LIBS ursatz_composer_engine composer_test_support
    INCLUDES ${PROJECT_SOURCE_DIR}/src DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
# Slow: about 34 s at -j4 (2026-11-21); test_grow_compose_rates_fast runs seed 1 of every case and setting.
ursatz_test(test_grow_compose_rates TARGET test_grow_compose_rates LABELS slow)
ursatz_test(test_grow_compose_rates_fast TARGET test_grow_compose_rates ARGS fast)

ursatz_test(test_motive_fidelity LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# The join of motive segments (R-808).
ursatz_test(test_motive_join LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src VALGRIND)

ursatz_test_executable(test_grow_fidelity LIBS ursatz_composer_engine composer_test_support
    INCLUDES ${PROJECT_SOURCE_DIR}/src DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_grow_fidelity_sentence TARGET test_grow_fidelity ARGS sentence)
ursatz_test(test_grow_fidelity_period TARGET test_grow_fidelity ARGS period)

ursatz_test(test_grow_fidelity_rank LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

# Slow: about 520 s at -j4 (2026-11-21): composes 80 themes for each of the three settings and reads every idea's fidelity; the fast set has test_grow_fidelity_sentence and _period.
ursatz_test(test_grow_fidelity_sweep LIBS ursatz_composer_engine composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures" LABELS slow)

# Seeding from a corpus (R-619): the Analyzer analyzes the seed corpora (tests/CMakeLists.txt builds them, as the workshop test does), so
# add_dependencies names the target defined there.
ursatz_test_executable(test_corpus_seed LIBS ursatz_composer_internal ursatz_analyzer composer_test_support ursatz_test_support
    DEFINITIONS COMPOSER_CLI_PATH="$<TARGET_FILE:ursatz>"
    COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    COMPOSER_SONATINAS_CORPUS="${CMAKE_BINARY_DIR}/tests/corpora/sonatinas-analyzed"
    COMPOSER_EMPTY_CORPUS="${CMAKE_BINARY_DIR}/tests/corpora/empty-analyzed")
add_dependencies(test_corpus_seed ursatz seed_corpora)
# Each mode runs in a directory of its own: the modes write files of the same names, and ctest -j runs them together.
# Slow: progression about 32 s at -j4 (2026-11-21); progression-smoke about 12 s and cli 10 s are kept in the fast set, same 2 s is fast.
# progression searches the corpus twice and fills seeds 1 to 5 and is slow; progression-smoke places a progression and fills seed 1.
foreach(mode motive same plan progression progression-smoke no-match cli)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/corpus_seed_${mode})
    set(labels)
    if(mode STREQUAL "progression")
        set(labels slow)
    endif()
    set(test_name test_corpus_seed_${mode})
    if(mode STREQUAL "progression-smoke")
        set(test_name test_corpus_seed_progression_smoke)
    endif()
    ursatz_test(${test_name} TARGET test_corpus_seed ARGS ${mode} LABELS ${labels}
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/corpus_seed_${mode})
endforeach()

# The critique entry (R-721): a motive and a period critiqued together, the period alone and twice, the critic group, and the refusals. It
# writes its requests and responses for test_api_schema.
ursatz_test(test_api_critique LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_critique_files)

# The critic (P68, R-719): the melody line of a motive and of a grown period, the eight evaluators over lines built by hand, and the
# rule entries pinned to the tables (test_critic_rules).
ursatz_test_executable(test_critic_line LIBS ursatz_composer_engine cjson composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_critic_line TARGET test_critic_line)
ursatz_test(test_critic_evaluators LIBS ursatz_composer_engine cjson composer_test_support)
ursatz_test_executable(test_critic_observe LIBS ursatz_composer_engine cjson composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_critic_observe TARGET test_critic_observe)
# The critic choosing among theme candidates (P68 B5, R-722): rank off changes nothing, rank on keeps the best of four and reports the rest.
# Slow (23 s alone, 35 s on CI, over the fast set's 30 s); its smoke writes the theme request and response with the critic that test_api_schema
# reads (api_theme_files), so it is the setup of the fixture api_responses_written and stays in the fast set.
ursatz_test_executable(test_critic_rank LIBS ursatz_composer_engine composer_test_support cjson INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_critic_rank TARGET test_critic_rank LABELS slow WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES RESOURCE_LOCK api_theme_files)
ursatz_test(test_critic_rank_smoke TARGET test_critic_rank ARGS smoke WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    PROPERTIES FIXTURES_SETUP api_responses_written RESOURCE_LOCK api_theme_files)

# The critic's ranking over the theme quality sweep (P68 gate 2, R-722): the eight cases with every P67 setting, seeds 1 to 5, rank on against rank off.
# Slow: seeds 1 to 5 of every case; the smoke runs seed 1 of the eight cases.
ursatz_test_executable(test_critic_rank_sweep LIBS ursatz_composer_engine cjson composer_test_support INCLUDES ${PROJECT_SOURCE_DIR}/src
    DEFINITIONS COMPOSER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
ursatz_test(test_critic_rank_sweep TARGET test_critic_rank_sweep LABELS slow)
ursatz_test(test_critic_rank_sweep_smoke TARGET test_critic_rank_sweep ARGS fast)
