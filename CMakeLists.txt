cmake_minimum_required(VERSION 3.16)
project(GamePlay-Tesla VERSION 0.5.5 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(GPT_BUILD_DIAGNOSTICS "Build Phase 1 read-only diagnostic tool" ON)
option(GPT_BUILD_LAUNCHER "Build native X11 GamePlay host & Steam library manager" ON)
option(GPT_BUILD_GAMEVIEW "Build GamePlayView package for platform-managed installation (requires QT4_INCLUDE)" OFF)
option(GPT_BUILD_BENCHMARKS_VULKAN "Build native Vulkan benchmark" OFF)
option(BUILD_TESTING "Build local tests" ON)

if(GPT_BUILD_DIAGNOSTICS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/diagnostics/CMakeLists.txt")
    add_subdirectory(src/diagnostics)
endif()

if(GPT_BUILD_LAUNCHER AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/launcher/CMakeLists.txt")
    add_subdirectory(src/launcher)
    install(PROGRAMS scripts/gameplay-storage.sh scripts/gameplay-session.sh scripts/gameplay-audio.sh
        scripts/gameplay-sleep-watch.sh scripts/gameplay-ui-recover.sh scripts/gameplay-uninstall.sh
        scripts/gameplay-gamepad.sh DESTINATION scripts)
endif()

if(GPT_BUILD_GAMEVIEW AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/gameview/CMakeLists.txt")
    add_subdirectory(src/gameview)
endif()

if(GPT_BUILD_BENCHMARKS_VULKAN AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/vulkan/CMakeLists.txt")
    add_subdirectory(benchmarks/vulkan)
endif()

if(BUILD_TESTING)
    enable_testing()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
        add_subdirectory(tests)
    endif()
endif()
