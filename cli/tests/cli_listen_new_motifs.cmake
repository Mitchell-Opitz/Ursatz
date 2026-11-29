# ursatz listen on new motifs (P73 B10, R-789, R-790): a batch of 8 blueprint-strategy themes at seed 300 with --heard writes 8 themes on 8 different motives with
# 8 different melodies, each manifest line says the seed it composed at, and a second batch at the same seed with the same file builds on none of the 8 motives.
# Run with: cmake -DURSATZ=<ursatz> -DWORK=<working directory> -P cli_listen_new_motifs.cmake

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

function(run)
    execute_process(COMMAND "${URSATZ}" ${ARGN} WORKING_DIRECTORY "${WORK}"
                    OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE status)
    set(OUT "${out}" PARENT_SCOPE)
    set(ERR "${err}" PARENT_SCOPE)
    set(STATUS "${status}" PARENT_SCOPE)
endfunction()

function(expect_status expected)
    run(${ARGN})
    if(NOT STATUS EQUAL expected)
        message(FATAL_ERROR "ursatz ${ARGN}: exit ${STATUS}, expected ${expected}\n${OUT}\n${ERR}")
    endif()
endfunction()

# the first batch: 8 themes, every one written
expect_status(0 listen --what themes --strategy blueprint --count 8 --seed 300 --heard heard.jsonl --out-dir first)
file(STRINGS "${WORK}/first/listen.jsonl" lines)
list(LENGTH lines line_count)
if(NOT line_count EQUAL 8)
    message(FATAL_ERROR "first/listen.jsonl has ${line_count} lines, expected 8")
endif()
set(melodies "")
foreach(line IN LISTS lines)
    string(JSON status GET "${line}" status)
    string(JSON composed_type TYPE "${line}" composed_seed)
    if(NOT status STREQUAL "ok" OR NOT composed_type STREQUAL "NUMBER")
        message(FATAL_ERROR "a theme of the first batch is not written with its composed seed: ${line}")
    endif()
endforeach()
# 8 different melodies: the 8 MIDI files differ pairwise
foreach(i RANGE 1 8)
    file(READ "${WORK}/first/0${i}.mid" bytes HEX)
    list(APPEND melodies "${bytes}")
endforeach()
list(REMOVE_DUPLICATES melodies)
list(LENGTH melodies different)
if(NOT different EQUAL 8)
    message(FATAL_ERROR "the 8 themes have ${different} different MIDI files")
endif()
# 8 different motives in the heard file
file(STRINGS "${WORK}/heard.jsonl" heard)
list(LENGTH heard heard_count)
list(REMOVE_DUPLICATES heard)
list(LENGTH heard motives)
if(NOT heard_count EQUAL 8 OR NOT motives EQUAL 8)
    message(FATAL_ERROR "heard.jsonl has ${heard_count} lines and ${motives} different motives, expected 8 and 8")
endif()

# the second batch at the same seed builds on none of them: the file has no motive twice, so the new ones are none of the 8
expect_status(0 listen --what themes --strategy blueprint --count 4 --seed 300 --heard heard.jsonl --out-dir second)
file(STRINGS "${WORK}/heard.jsonl" all)
list(LENGTH all all_count)
list(REMOVE_DUPLICATES all)
list(LENGTH all all_distinct)
if(NOT all_count EQUAL all_distinct OR all_count LESS 9)
    message(FATAL_ERROR "the second batch repeats a heard motive: ${all_distinct} different of ${all_count}")
endif()
message(STATUS "cli_listen_new_motifs: ok (${all_count} motives heard)")
