if(NOT DEFINED OCC_EXE OR NOT DEFINED PROFILE_DIR)
    message(FATAL_ERROR "OCC_EXE and PROFILE_DIR are required")
endif()

# Force this fixture to exercise first-time native profile generation.
file(REMOVE "${PROFILE_DIR}/native.target")

execute_process(
    COMMAND "${OCC_EXE}" --target list
    RESULT_VARIABLE list_result
    OUTPUT_VARIABLE list_output
    ERROR_VARIABLE list_error
)
if(NOT list_result EQUAL 0 OR NOT list_output MATCHES "Linux64.target")
    message(FATAL_ERROR "--target list failed: ${list_error}\n${list_output}")
endif()


# Explicit and implicit native selection both compile for the host family.
get_filename_component(OCC_RUNTIME_DIR "${PROFILE_DIR}" DIRECTORY)
set(native_work_dir "${OCC_RUNTIME_DIR}/occ_native_cli_test")
file(MAKE_DIRECTORY "${native_work_dir}")
foreach(native_mode IN ITEMS "explicit" "implicit")
    if(native_mode STREQUAL "explicit")
        set(native_args --native)
        set(expected_native_message "Acik native host target secildi")
    else()
        set(native_args)
        set(expected_native_message "Otomatik native host target secildi")
    endif()
    execute_process(
        COMMAND "${OCC_EXE}" ${native_args} --stop-after-verify
            "${CMAKE_CURRENT_LIST_DIR}/test_oir_lowering_cli.nxf"
        WORKING_DIRECTORY "${native_work_dir}"
        RESULT_VARIABLE native_compile_result
        OUTPUT_VARIABLE native_compile_output
        ERROR_VARIABLE native_compile_error
    )
    if(NOT native_compile_result EQUAL 0 OR
       NOT "${native_compile_output}" MATCHES "${expected_native_message}")
        message(FATAL_ERROR
            "Native ${native_mode} compilation failed: ${native_compile_error}\n${native_compile_output}")
    endif()
endforeach()
file(REMOVE_RECURSE "${native_work_dir}")

# Native family selection must create a reusable host-specific target descriptor.
set(native_profile_file "${PROFILE_DIR}/native.target")
if(NOT EXISTS "${native_profile_file}")
    message(FATAL_ERROR "Native selection did not create targets/native.target")
endif()
file(READ "${native_profile_file}" native_profile_text)
if(NOT native_profile_text MATCHES "OCC_NATIVE_PROFILE_SCHEMA=1" OR
   NOT native_profile_text MATCHES "OCC_NATIVE_CONTENT_HASH=" OR
   NOT native_profile_text MATCHES "isa_extensions")
    message(FATAL_ERROR "Generated native.target is missing schema, integrity or ISA baseline metadata")
endif()
execute_process(
    COMMAND "${OCC_EXE}" --native-profile
    RESULT_VARIABLE native_profile_result
    OUTPUT_VARIABLE native_profile_output
    ERROR_VARIABLE native_profile_error
)
if(NOT native_profile_result EQUAL 0 OR
   NOT "${native_profile_output}" MATCHES "native.target")
    message(FATAL_ERROR
        "--native-profile did not validate/reuse native.target: ${native_profile_output}${native_profile_error}")
endif()

# O4 may use the native family default, but must not infer a CPU model.
execute_process(
    COMMAND "${OCC_EXE}" --o4
        "${CMAKE_CURRENT_LIST_DIR}/test_oir_optimizer_cli.nxf"
    RESULT_VARIABLE o4_native_result
    OUTPUT_VARIABLE o4_native_output
    ERROR_VARIABLE o4_native_error
)
if(o4_native_result EQUAL 0 OR
   NOT "${o4_native_error}" MATCHES "--cpu <cpu_implementation_profile> zorunludur" OR
   NOT "${o4_native_output}" MATCHES "Otomatik native host target secildi")
    message(FATAL_ERROR
        "O4 must resolve native family but reject a missing CPU profile: ${o4_native_output}${o4_native_error}")
endif()

# Native host selection is mutually exclusive with an explicit family profile.
foreach(native_flag IN ITEMS "--native" "-native")
    execute_process(
        COMMAND "${OCC_EXE}" "${native_flag}" --target list
        RESULT_VARIABLE native_conflict_result
        OUTPUT_VARIABLE native_conflict_output
        ERROR_VARIABLE native_conflict_error
    )
    if(native_conflict_result EQUAL 0 OR
       NOT "${native_conflict_error}" MATCHES "--native/-native ile --target")
        message(FATAL_ERROR
            "${native_flag} must reject an explicit --target: ${native_conflict_output}${native_conflict_error}")
    endif()
endforeach()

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
