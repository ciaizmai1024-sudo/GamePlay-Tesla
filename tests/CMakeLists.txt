find_program(PYTHON3_BIN python3 REQUIRED)
if(TARGET gameplay-diag)
    add_test(NAME diag-json-schema
        COMMAND "${PYTHON3_BIN}" "${CMAKE_CURRENT_SOURCE_DIR}/test_diag_json.py" "$<TARGET_FILE:gameplay-diag>")
endif()

add_executable(test_gameplay_layout test_gameplay_layout.cpp)
target_include_directories(test_gameplay_layout PRIVATE "${PROJECT_SOURCE_DIR}/src/gameview")
target_compile_options(test_gameplay_layout PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME gameplay-layout COMMAND test_gameplay_layout)

add_executable(test_steam_acf test_steam_acf.c)
target_include_directories(test_steam_acf PRIVATE "${PROJECT_SOURCE_DIR}/src/launcher")
target_compile_options(test_steam_acf PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME steam-acf COMMAND test_steam_acf)

add_test(NAME storage-script
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_storage_script.sh" "${PROJECT_SOURCE_DIR}/scripts/gameplay-storage.sh")
