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
    COMMAND "${OCC_EXE}" --o1 "${local_source}" --target BareMetal64
    WORKING_DIRECTORY "${WORK_DIR}"
    RESULT_VARIABLE occ_result
    OUTPUT_VARIABLE occ_stdout
    ERROR_VARIABLE occ_stderr
)
if(NOT occ_result EQUAL 0)
    message(FATAL_ERROR
        "OCC --o1 failed (exit=${occ_result}):\n${occ_stdout}\n${occ_stderr}")
endif()

if(NOT EXISTS "${module_artifact}" OR NOT EXISTS "${assembly_artifact}" OR
   NOT EXISTS "${stage_assembly}")
    message(FATAL_ERROR
        "O1 pipeline did not persist the verified module and Codegen outputs:\n"
        "${occ_stdout}\n${occ_stderr}")
endif()
if(EXISTS "${legacy_assembly}")
    message(FATAL_ERROR
        "The legacy text Codegen bridge must not bypass the selected O1 OIR artifact.")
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

file(READ "${stage_assembly}" optimized_assembly)
string(FIND "${optimized_assembly}" "0x00000030" folded_result)
if(folded_result LESS 0)
    message(FATAL_ERROR
        "O1 did not fold the unsigned expression 42 + 3 * 2 to 48:\n${optimized_assembly}")
endif()
string(FIND "${optimized_assembly}" "imul" multiply_instruction)
string(FIND "${optimized_assembly}" "add eax, ebx" add_instruction)
string(FIND "${optimized_assembly}" "cmp eax, ebx" compare_instruction)
if(NOT multiply_instruction LESS 0 OR NOT add_instruction LESS 0 OR
   NOT compare_instruction LESS 0)
    message(FATAL_ERROR
        "O1 output still contains arithmetic/comparison instructions that should have been folded:\n${optimized_assembly}")
endif()

string(FIND "${occ_stdout}" "O1 secildigi" skipped_legacy_message)
if(skipped_legacy_message LESS 0)
    message(FATAL_ERROR "OCC did not report that the legacy bridge was skipped for O1.")
endif()

file(GLOB temporary_artifacts "${module_artifact}.tmp.*")
list(LENGTH temporary_artifacts temporary_count)
if(NOT temporary_count EQUAL 0)
    message(FATAL_ERROR "Temporary module artifacts were left behind: ${temporary_artifacts}")
endif()

message(STATUS "OCC --o1 completed Optimizer -> independent Verifier -> Codegen")
