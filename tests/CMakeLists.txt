find_program(PYTHON3_BIN python3 REQUIRED)
if(TARGET gameplay-diag)
    add_test(NAME diag-json-schema
        COMMAND "${PYTHON3_BIN}" "${CMAKE_CURRENT_SOURCE_DIR}/test_diag_json.py" "$<TARGET_FILE:gameplay-diag>")
endif()

add_executable(test_gameplay_layout test_gameplay_layout.cpp)
target_include_directories(test_gameplay_layout PRIVATE "${PROJECT_SOURCE_DIR}/src/gameview")
target_compile_options(test_gameplay_layout PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME gameplay-layout COMMAND test_gameplay_layout)

add_executable(test_gameplay_park test_gameplay_park.cpp)
add_test(NAME gameplay-park COMMAND test_gameplay_park)

add_executable(test_steam_overlay test_steam_overlay.c)
add_test(NAME steam-overlay COMMAND test_steam_overlay)

add_executable(test_gameplay_perf test_gameplay_perf.c)
add_test(NAME gameplay-perf COMMAND test_gameplay_perf)

find_program(XVFB_RUN xvfb-run)
find_program(XVFB_SERVER Xvfb)
find_program(XMESSAGE xmessage)
find_program(XWININFO xwininfo)
find_program(XPROP xprop)
find_program(XAUTH xauth)
if(TARGET gameplay-host AND XVFB_RUN AND XVFB_SERVER AND XMESSAGE AND XWININFO AND XPROP AND XAUTH)
    add_test(NAME xwayland-recovery
        COMMAND "${XVFB_RUN}" -a -n 90 "${PYTHON3_BIN}"
                "${CMAKE_CURRENT_SOURCE_DIR}/test_xwayland_recovery.py" "$<TARGET_FILE:gameplay-host>")
    set_tests_properties(xwayland-recovery PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 45)
endif()

add_executable(test_steam_acf test_steam_acf.c)
target_include_directories(test_steam_acf PRIVATE "${PROJECT_SOURCE_DIR}/src/launcher")
target_compile_options(test_steam_acf PRIVATE -Wall -Wextra -Wpedantic)
add_test(NAME steam-acf COMMAND test_steam_acf)

add_test(NAME gameplay-ui-recovery
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_ui_recovery.sh" "${PROJECT_SOURCE_DIR}/scripts/gameplay-ui-recover.sh")

add_test(NAME gameplay-sleep-watch
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_sleep_watch.sh" "${PROJECT_SOURCE_DIR}/scripts/gameplay-sleep-watch.sh")

add_test(NAME gameplay-gamepad
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_gameplay_gamepad.sh" "${PROJECT_SOURCE_DIR}/scripts/gameplay-gamepad.sh")

add_test(NAME gameplay-audio
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_gameplay_audio.sh" "${PROJECT_SOURCE_DIR}/scripts/gameplay-audio.sh")

add_test(NAME storage-script
    COMMAND sh "${CMAKE_CURRENT_SOURCE_DIR}/test_storage_script.sh" "${PROJECT_SOURCE_DIR}/scripts/gameplay-storage.sh")
