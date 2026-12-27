find_program(PYTHON3_BIN python3 REQUIRED)
if(TARGET gameplay-diag)
    add_test(NAME diag-json-schema
        COMMAND "${PYTHON3_BIN}" "${CMAKE_CURRENT_SOURCE_DIR}/test_diag_json.py" "$<TARGET_FILE:gameplay-diag>")
endif()

add_executable(test_gameplay_layout test_gameplay_layout.cpp)
target_include_directories(test_gameplay_layout PRIVATE "${PROJECT_SOURCE_DIR}/src/gameview")
target_compile_options(test_gameplay_layout PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME gameplay-layout COMMAND test_gameplay_layout)

add_executable(test_steam_overlay test_steam_overlay.c)
add_test(NAME steam-overlay COMMAND test_steam_overlay)

add_executable(test_steam_acf test_steam_acf.c)
target_include_directories(test_steam_acf PRIVATE "${PROJECT_SOURCE_DIR}/src/launcher")
target_compile_options(test_steam_acf PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME steam-acf COMMAND test_steam_acf)

add_test(NAME gameplay-gamepad
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_gameplay_gamepad.sh" "${PROJECT_SOURCE_DIR}/scripts/gameplay-gamepad.sh")

add_test(NAME gameplay-audio
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_gameplay_audio.sh" "${PROJECT_SOURCE_DIR}/scripts/gameplay-audio.sh")

add_test(NAME storage-script
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_storage_script.sh" "${PROJECT_SOURCE_DIR}/scripts/gameplay-storage.sh")
