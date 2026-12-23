if(NOT DEFINED OCC_EXE OR NOT DEFINED SOURCE_FILE OR
   NOT DEFINED WORK_DIR OR NOT DEFINED PROFILE_DIR OR
   NOT DEFINED CPU_PROFILE_FIXTURE)
    message(FATAL_ERROR
        "OCC_EXE, SOURCE_FILE, WORK_DIR, PROFILE_DIR and CPU_PROFILE_FIXTURE are required")
endif()
if(NOT EXISTS "${OCC_EXE}" OR NOT EXISTS "${SOURCE_FILE}" OR
   NOT EXISTS "${CPU_PROFILE_FIXTURE}")
    message(FATAL_ERROR "OCC executable, O4 source or synthetic CPU fixture is missing")
endif()

set(cpu_profile_name "O4SyntheticCPU")
set(cpu_profile_path "${PROFILE_DIR}/${cpu_profile_name}.target")
if(EXISTS "${cpu_profile_path}")
    message(FATAL_ERROR
        "Refusing to overwrite an existing Target Profile: ${cpu_profile_path}")
endif()
file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}" "${PROFILE_DIR}")
configure_file("${CPU_PROFILE_FIXTURE}" "${cpu_profile_path}" COPYONLY)
file(COPY "${SOURCE_FILE}" DESTINATION "${WORK_DIR}")
get_filename_component(source_name "${SOURCE_FILE}" NAME)
get_filename_component(source_stem "${SOURCE_FILE}" NAME_WE)
set(local_source "${WORK_DIR}/${source_name}")
set(module_artifact "${WORK_DIR}/${source_stem}.module.oir")
set(assembly_artifact "${WORK_DIR}/${source_stem}.assembly.oir")
set(stage_assembly "${WORK_DIR}/${source_stem}.stage.s")
set(legacy_assembly "${WORK_DIR}/${source_stem}.s")

execute_process(
    COMMAND "${OCC_EXE}" --o4 --target BareMetal64 --cpu "${cpu_profile_name}"
        --stop-after-verify "${local_source}"
    WORKING_DIRECTORY "${WORK_DIR}"
    RESULT_VARIABLE occ_result
    OUTPUT_VARIABLE occ_stdout
    ERROR_VARIABLE occ_stderr
)
file(REMOVE "${cpu_profile_path}")
if(NOT occ_result EQUAL 0)
    message(FATAL_ERROR
        "OCC O4 pipeline failed (exit=${occ_result}):\n${occ_stdout}\n${occ_stderr}")
endif()

if(NOT EXISTS "${module_artifact}")
    message(FATAL_ERROR
        "O4 pipeline did not persist its final verified OIR_MODULE:\n${occ_stdout}\n${occ_stderr}")
endif()
if(EXISTS "${assembly_artifact}" OR EXISTS "${stage_assembly}" OR
   EXISTS "${legacy_assembly}")
    message(FATAL_ERROR
        "Codegen output was produced despite --stop-after-verify.")
endif()

file(SIZE "${module_artifact}" module_size)
if(module_size LESS 96)
    message(FATAL_ERROR "Post-O4 OIR_MODULE is unexpectedly small: ${module_size}")
endif()
file(READ "${module_artifact}" module_magic LIMIT 4 HEX)
if(NOT module_magic STREQUAL "4f495231")
    message(FATAL_ERROR "Post-O4 artifact has invalid OIR signature: ${module_magic}")
endif()
file(READ "${module_artifact}" module_producer OFFSET 20 LIMIT 4 HEX)
if(NOT module_producer STREQUAL "08000000")
    message(FATAL_ERROR
        "O4 output did not pass through the independent Verifier (producer=${module_producer})")
endif()

set(previous_pass_position -1)
foreach(pass_id RANGE 1 13)
    string(FIND "${occ_stdout}" "pass=${pass_id} verified" pass_position)
    if(pass_position LESS 0)
        message(FATAL_ERROR
            "O4 did not execute and independently verify pass ${pass_id}:\n${occ_stdout}\n${occ_stderr}")
    endif()
    if(NOT previous_pass_position LESS pass_position)
        message(FATAL_ERROR
            "O4 passes were not executed in numeric order at pass ${pass_id}:\n${occ_stdout}")
    endif()
    set(previous_pass_position ${pass_position})
endforeach()

string(FIND "${occ_stdout}" "Verifier cikisinda duruldu; Codegen calistirilmadi." stop_message)
if(stop_message LESS 0)
    message(FATAL_ERROR "OCC did not honor --stop-after-verify for O4.")

file(GLOB temporary_artifacts "${module_artifact}.tmp.*")
list(LENGTH temporary_artifacts temporary_count)
if(NOT temporary_count EQUAL 0)
    message(FATAL_ERROR "Temporary O4 module artifacts were left behind: ${temporary_artifacts}")
endif()

message(STATUS
    "O4 host pipeline executed Pass 1-13 with independent verification after every pass using a synthetic CPU fixture; Codegen was intentionally skipped")
