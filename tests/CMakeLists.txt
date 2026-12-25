find_program(PYTHON3_BIN python3 REQUIRED)
add_test(NAME diag-json-schema
    COMMAND "${PYTHON3_BIN}" "${CMAKE_CURRENT_SOURCE_DIR}/test_diag_json.py" "$<TARGET_FILE:gameplay-diag>")
