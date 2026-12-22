if(NOT DEFINED OCC_EXE OR NOT DEFINED PROFILE_DIR)
    message(FATAL_ERROR "OCC_EXE and PROFILE_DIR are required")
endif()

execute_process(
    COMMAND "${OCC_EXE}" --target list
    RESULT_VARIABLE list_result
    OUTPUT_VARIABLE list_output
    ERROR_VARIABLE list_error
)
if(NOT list_result EQUAL 0 OR NOT list_output MATCHES "Linux64.target2")
    message(FATAL_ERROR "--target list failed: ${list_error}\n${list_output}")
endif()

set(profile_name "OccCliProfileFixture")
set(input_file "${CMAKE_CURRENT_BINARY_DIR}/occ_target_new_input.txt")
set(profile_file "${PROFILE_DIR}/${profile_name}.target2")
get_filename_component(target_root "${PROFILE_DIR}" DIRECTORY)
set(legacy_file "${target_root}/${profile_name}.target")
file(WRITE "${input_file}" "${profile_name}\n")
execute_process(
    COMMAND "${OCC_EXE}" --target new
    INPUT_FILE "${input_file}"
    RESULT_VARIABLE new_result
    OUTPUT_VARIABLE new_output
    ERROR_VARIABLE new_error
)
if(NOT new_result EQUAL 0 OR NOT EXISTS "${profile_file}" OR NOT EXISTS "${legacy_file}")
    message(FATAL_ERROR "--target new failed: ${new_error}\n${new_output}")
endif()
file(READ "${profile_file}" profile_text)
if(NOT profile_text MATCHES "schema_major = 0" OR
   NOT profile_text MATCHES "schema_minor = 1" OR
   NOT profile_text MATCHES "scheduling_complete = false")
    message(FATAL_ERROR "New profile scaffold must remain invalid and expose schema 2.1 scheduling fields")
endif()
file(READ "${legacy_file}" legacy_text)
if(NOT legacy_text MATCHES "spec_version = 0.0")
    message(FATAL_ERROR "Legacy backend scaffold must remain invalid until completed")
endif()
file(REMOVE "${profile_file}" "${legacy_file}" "${input_file}")
