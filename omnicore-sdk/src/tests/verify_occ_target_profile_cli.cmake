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
set(profile_file "${PROFILE_DIR}/${profile_name}.target")
file(WRITE "${input_file}" "${profile_name}\n")
execute_process(
    COMMAND "${OCC_EXE}" --target new
    INPUT_FILE "${input_file}"
    RESULT_VARIABLE new_result
    OUTPUT_VARIABLE new_output
    ERROR_VARIABLE new_error
)
if(NOT new_result EQUAL 0 OR NOT EXISTS "${profile_file}")
    message(FATAL_ERROR "--target new failed: ${new_error}\n${new_output}")
endif()
file(READ "${profile_file}" profile_text)
if(NOT profile_text MATCHES "schema_major = 2" OR
   NOT profile_text MATCHES "schema_minor = 0" OR
   NOT profile_text MATCHES "profile_id = \"${profile_name}\"")
    message(FATAL_ERROR "New unified Target Profile scaffold must use schema 2.0 and its selected ID")
endif()
file(REMOVE "${profile_file}" "${input_file}")
