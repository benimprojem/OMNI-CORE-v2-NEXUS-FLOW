if(NOT DEFINED OCC_EXE OR NOT DEFINED SOURCE_FILE OR NOT DEFINED WORK_DIR)
    message(FATAL_ERROR "OCC_EXE, SOURCE_FILE and WORK_DIR are required")
endif()
if(NOT EXISTS "${OCC_EXE}" OR NOT EXISTS "${SOURCE_FILE}")
    message(FATAL_ERROR "OCC executable or O3 optimizer fixture is missing")
endif()

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")
file(COPY "${SOURCE_FILE}" DESTINATION "${WORK_DIR}")
get_filename_component(source_name "${SOURCE_FILE}" NAME)
get_filename_component(source_stem "${SOURCE_FILE}" NAME_WE)
set(local_source "${WORK_DIR}/${source_name}")
set(module_artifact "${WORK_DIR}/${source_stem}.module.oir")
set(assembly_artifact "${WORK_DIR}/${source_stem}.assembly.oir")
set(stage_assembly "${WORK_DIR}/${source_stem}.stage.s")
set(legacy_assembly "${WORK_DIR}/${source_stem}.s")

execute_process(
    COMMAND "${OCC_EXE}" --o3-test-only --stop-after-verify
        "${local_source}" --target BareMetal64
    WORKING_DIRECTORY "${WORK_DIR}"
    RESULT_VARIABLE occ_result
    OUTPUT_VARIABLE occ_stdout
    ERROR_VARIABLE occ_stderr
)
if(NOT occ_result EQUAL 0)
    message(FATAL_ERROR
        "OCC test-only O3 pipeline failed (exit=${occ_result}):\n${occ_stdout}\n${occ_stderr}")
endif()

if(NOT EXISTS "${module_artifact}")
    message(FATAL_ERROR
        "O3 pipeline did not persist its final verified OIR_MODULE:\n${occ_stdout}\n${occ_stderr}")
endif()
if(EXISTS "${assembly_artifact}" OR EXISTS "${stage_assembly}" OR
   EXISTS "${legacy_assembly}")
    message(FATAL_ERROR
        "Codegen output was produced despite --stop-after-verify.")
endif()

file(SIZE "${module_artifact}" module_size)
if(module_size LESS 96)
    message(FATAL_ERROR "Post-O3 OIR_MODULE is unexpectedly small: ${module_size}")
endif()
file(READ "${module_artifact}" module_magic LIMIT 4 HEX)
if(NOT module_magic STREQUAL "4f495231")
    message(FATAL_ERROR "Post-O3 artifact has invalid OIR signature: ${module_magic}")
endif()
file(READ "${module_artifact}" module_producer OFFSET 20 LIMIT 4 HEX)
if(NOT module_producer STREQUAL "08000000")
    message(FATAL_ERROR
        "O3 output did not pass through the independent Verifier (producer=${module_producer})")
endif()

set(previous_pass_position -1)
foreach(pass_id RANGE 1 12)
    string(FIND "${occ_stdout}" "pass=${pass_id} verified" pass_position)
    if(pass_position LESS 0)
        message(FATAL_ERROR
            "O3 did not execute and independently verify pass ${pass_id}:\n${occ_stdout}\n${occ_stderr}")
    endif()
    if(NOT previous_pass_position LESS pass_position)
        message(FATAL_ERROR
            "O3 passes were not executed in numeric order at pass ${pass_id}:\n${occ_stdout}")
    endif()
    set(previous_pass_position ${pass_position})
endforeach()

string(FIND "${occ_stdout}" "Verifier cikisinda duruldu; Codegen calistirilmadi." stop_message)
if(stop_message LESS 0)
    message(FATAL_ERROR "OCC did not honor --stop-after-verify for O3.")

file(GLOB temporary_artifacts "${module_artifact}.tmp.*")
list(LENGTH temporary_artifacts temporary_count)
if(NOT temporary_count EQUAL 0)
    message(FATAL_ERROR "Temporary O3 module artifacts were left behind: ${temporary_artifacts}")
endif()

message(STATUS "O3 host pipeline executed Pass 1-12 with independent verification after every pass; Codegen was intentionally skipped")
