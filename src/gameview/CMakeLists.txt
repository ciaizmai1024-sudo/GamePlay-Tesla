set(GPT_QT_VERSION "4.8.7" CACHE STRING "Qt 4 version matching target host firmware")
find_path(QT4_INCLUDE QtCore/QObject HINTS ENV QT4_INCLUDE /usr/include/qt4)
if(NOT EXISTS "${QT4_INCLUDE}/QtCore/QObject" OR NOT EXISTS "${QT4_INCLUDE}/QtCore/qglobal.h")
    message(FATAL_ERROR "GPT_BUILD_GAMEVIEW=ON requires -DQT4_INCLUDE=/path/to/qt4 (Qt ${GPT_QT_VERSION} headers). This repo does not redistribute Qt headers.")
endif()

file(STRINGS "${QT4_INCLUDE}/QtCore/qglobal.h" gpt_qt_ver REGEX "^# *define +QT_VERSION_STR +\"")
string(REGEX REPLACE "^[^\"]*\"([^\"]*)\".*$" "\\1" gpt_qt_ver "${gpt_qt_ver}")
if(NOT gpt_qt_ver STREQUAL GPT_QT_VERSION)
    message(FATAL_ERROR "QT4_INCLUDE has Qt '${gpt_qt_ver}', expected '${GPT_QT_VERSION}'")
endif()

set(GPT_PROFILE_DIR "${PROJECT_SOURCE_DIR}/cmake/gameview" CACHE PATH "Directory containing qtcar.{layout,buildids,appbox}")
foreach(f qtcar.layout qtcar.buildids qtcar.appbox)
    if(NOT EXISTS "${GPT_PROFILE_DIR}/${f}")
        message(FATAL_ERROR "Missing ${GPT_PROFILE_DIR}/${f}")
    endif()
    file(STRINGS "${GPT_PROFILE_DIR}/${f}" _lines)
    foreach(_ln IN LISTS _lines)
        if(_ln MATCHES "^([A-Z0-9_]+)=(.+)$")
            set("${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}")
        endif()
    endforeach()
endforeach()

# Qt symbols are resolved at load time by the host process.
add_library(GamePlayView MODULE gameplay_view.cpp)
target_include_directories(GamePlayView PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(GamePlayView SYSTEM PRIVATE "${QT4_INCLUDE}" "${QT4_INCLUDE}/QtCore")
target_compile_definitions(GamePlayView PRIVATE
    GPT_VIEW_SIZE=${GPT_VIEW_SIZE}
    GPT_QTCAR_GUI_BUILD_ID="${GPT_QTCAR_GUI_BUILD_ID}"
    GPT_QTCAR_FRAMEWORK_BUILD_ID="${GPT_QTCAR_FRAMEWORK_BUILD_ID}"
    GPT_QTCAR_QTCORE_BUILD_ID="${GPT_QTCAR_QTCORE_BUILD_ID}"
)
target_compile_options(GamePlayView PRIVATE -Wall -Wextra -Wpedantic)
target_link_options(GamePlayView PRIVATE -Wl,-z,relro,-z,now)
target_link_libraries(GamePlayView PRIVATE ${CMAKE_DL_LIBS})
set_target_properties(GamePlayView PROPERTIES
    C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN YES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/apps/GamePlayView"
)
configure_file("${PROJECT_SOURCE_DIR}/assets/app.conf" "${CMAKE_BINARY_DIR}/apps/GamePlayView/app.conf" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/assets/gameplay.png" "${CMAKE_BINARY_DIR}/apps/GamePlayView/gameplay.png" COPYONLY)

# Package view assets only. Registration belongs to the platform app manager.
install(TARGETS GamePlayView LIBRARY DESTINATION apps/GamePlayView
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
install(FILES "${PROJECT_SOURCE_DIR}/assets/app.conf" "${PROJECT_SOURCE_DIR}/assets/gameplay.png"
    DESTINATION apps/GamePlayView)
install(PROGRAMS "${PROJECT_SOURCE_DIR}/scripts/gameplay-install.sh" DESTINATION scripts)
