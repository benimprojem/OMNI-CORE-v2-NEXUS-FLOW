if(NOT DEFINED OCC_EXE OR NOT DEFINED SOURCE_FILE OR NOT DEFINED WORK_DIR)
    message(FATAL_ERROR "OCC_EXE, SOURCE_FILE and WORK_DIR are required")
endif()
if(NOT EXISTS "${OCC_EXE}" OR NOT EXISTS "${SOURCE_FILE}")
    message(FATAL_ERROR "OCC executable or optimizer fixture is missing")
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
    COMMAND "${OCC_EXE}" --o1 --stop-after-verify "${local_source}" --target BareMetal64
    WORKING_DIRECTORY "${WORK_DIR}"
    RESULT_VARIABLE occ_result
    OUTPUT_VARIABLE occ_stdout
    ERROR_VARIABLE occ_stderr
)
if(NOT occ_result EQUAL 0)
    message(FATAL_ERROR
        "OCC --o1 failed (exit=${occ_result}):\n${occ_stdout}\n${occ_stderr}")
endif()

if(NOT EXISTS "${module_artifact}")
    message(FATAL_ERROR
        "O1 pipeline did not persist its final verified OIR_MODULE:\n"
        "${occ_stdout}\n${occ_stderr}")
endif()
if(EXISTS "${assembly_artifact}" OR EXISTS "${stage_assembly}" OR
   EXISTS "${legacy_assembly}")
    message(FATAL_ERROR
        "Codegen output was produced even though --stop-after-verify was selected.")
endif()

file(SIZE "${module_artifact}" module_size)
if(module_size LESS 96)
    message(FATAL_ERROR "Post-optimization OIR_MODULE is unexpectedly small: ${module_size}")
endif()
file(READ "${module_artifact}" module_magic LIMIT 4 HEX)
if(NOT module_magic STREQUAL "4f495231")
    message(FATAL_ERROR "Post-optimization artifact has invalid OIR signature: ${module_magic}")
endif()
file(READ "${module_artifact}" module_producer OFFSET 20 LIMIT 4 HEX)
if(NOT module_producer STREQUAL "08000000")
    message(FATAL_ERROR
        "Optimizer output did not pass through the independent Verifier (producer=${module_producer})")
endif()

string(FIND "${occ_stdout}" "pass=1 verified" pass_one_verified)
string(FIND "${occ_stdout}" "pass=2 verified" pass_two_verified)
string(FIND "${occ_stdout}" "pass=3 verified" pass_three_verified)
string(FIND "${occ_stdout}" "pass=4 verified" pass_four_verified)
string(FIND "${occ_stdout}" "pass=5 verified" pass_five_verified)
if(pass_one_verified LESS 0 OR pass_two_verified LESS 0 OR
   pass_three_verified LESS 0 OR pass_four_verified LESS 0 OR
   pass_five_verified LESS 0)
    message(FATAL_ERROR
        "O1 did not execute and independently verify all five registered passes:\n${occ_stdout}\n${occ_stderr}")
endif()

string(FIND "${occ_stdout}" "pass=2 verified" identities_verified_position)
string(FIND "${occ_stdout}" "pass=3 verified" forwarding_verified_position)
string(FIND "${occ_stdout}" "pass=4 verified" cfg_verified_position)
string(FIND "${occ_stdout}" "pass=5 verified" dce_verified_position)
if(identities_verified_position LESS 0 OR forwarding_verified_position LESS 0 OR
   cfg_verified_position LESS 0 OR dce_verified_position LESS 0 OR
   NOT identities_verified_position LESS forwarding_verified_position OR
   NOT forwarding_verified_position LESS cfg_verified_position OR
   NOT cfg_verified_position LESS dce_verified_position)
    message(FATAL_ERROR
        "O1 must verify local identities, SSA forwarding (3), CFG cleanup (4) and DCE (5) in numeric dependency order:\n${occ_stdout}\n${occ_stderr}")
endif()

string(FIND "${occ_stdout}" "Verifier cikisinda duruldu; Codegen calistirilmadi." stop_message)
if(stop_message LESS 0)
    message(FATAL_ERROR "OCC did not honor --stop-after-verify.")
endif()

file(GLOB temporary_artifacts "${module_artifact}.tmp.*")
list(LENGTH temporary_artifacts temporary_count)
if(NOT temporary_count EQUAL 0)
    message(FATAL_ERROR "Temporary module artifacts were left behind: ${temporary_artifacts}")
endif()

message(STATUS "OCC --o1 completed all registered passes with independent verification; Codegen was intentionally skipped")
