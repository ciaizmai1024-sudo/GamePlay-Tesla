find_package(X11 REQUIRED)
find_package(Threads REQUIRED)

add_executable(gameplay-host gameplay_host.c gameplay_perf.c)
target_include_directories(gameplay-host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/src/gameview")
target_compile_options(gameplay-host PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(gameplay-host PRIVATE X11::X11 X11::Xext Threads::Threads ${CMAKE_DL_LIBS})

install(TARGETS gameplay-host RUNTIME DESTINATION bin)
