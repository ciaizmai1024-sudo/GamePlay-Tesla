cmake_minimum_required(VERSION 3.16)
project(GamePlay-Tesla VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(GPT_BUILD_DIAGNOSTICS "Build Phase 1 read-only diagnostic tool" ON)
option(GPT_BUILD_BENCHMARKS_VULKAN "Build native Vulkan benchmark" OFF)
option(BUILD_TESTING "Build local tests" ON)

if(GPT_BUILD_DIAGNOSTICS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/diagnostics/CMakeLists.txt")
    add_subdirectory(src/diagnostics)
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
