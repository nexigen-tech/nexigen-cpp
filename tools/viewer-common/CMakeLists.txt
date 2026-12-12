# nexigen_viewer_common — shared layer for the realtime viewers (change
# viewer-common).
#
# Two targets, and the split is the point:
#
#   nexigen_viewer_common     GUI-free state (eco trigger, resource guard,
#                             resource mode). Headless paths and every viewer
#                             test binary link only this.
#   nexigen_viewer_common_ui  GUI types (theme, splash image and the one splash
#                             render). Built only when a viewer window is
#                             enabled, because it links the pinned GUI stack.
#
# A headless build never reaches imgui.h, GLFW or OpenGL through this file: the
# UI target is created only under the three viewer GUI gates that also include
# cmake/GuiDependencies.cmake.
#
# The directory itself is added by tools/CMakeLists.txt only when at least one
# viewer is enabled: the layer has no other consumer.

set(NEXIGEN_VIEWER_COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(nexigen_viewer_common STATIC
    src/resource_guard.cpp)
add_library(nexigen::viewer::common ALIAS nexigen_viewer_common)
target_include_directories(nexigen_viewer_common PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_VIEWER_COMMON_DIR}/include>)
target_compile_definitions(nexigen_viewer_common PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_viewer_common PUBLIC nexigen_core)

# Headless test target: model-level checks only, no GUI dependency.
add_executable(nexigen_viewer_common_tests
    tests/viewer_common_test.cpp)
target_link_libraries(nexigen_viewer_common_tests PRIVATE nexigen_viewer_common)
add_test(NAME nexigen_viewer_common_tests COMMAND nexigen_viewer_common_tests)
set_tests_properties(nexigen_viewer_common_tests PROPERTIES
    TIMEOUT 60 LABELS "tools;viewer-common")

if((NEXIGEN_BUILD_CANVIEW AND NEXIGEN_CANVIEW_GUI)
   OR (NEXIGEN_BUILD_LOGVIEW AND NEXIGEN_LOGVIEW_GUI)
   OR (NEXIGEN_BUILD_VIDEOVIEW AND NEXIGEN_VIDEOVIEW_GUI))
    add_library(nexigen_viewer_common_ui STATIC
        src/theme.cpp
        src/splash_image.cpp)
    add_library(nexigen::viewer::ui ALIAS nexigen_viewer_common_ui)
    target_include_directories(nexigen_viewer_common_ui PUBLIC
        $<BUILD_INTERFACE:${NEXIGEN_VIEWER_COMMON_DIR}/include>)
    target_link_libraries(nexigen_viewer_common_ui PUBLIC
        nexigen_viewer_common nexigen_imgui nexigen_glfw PNG::PNG)

    # Embed the startup splash PNG at configure time so the layer (and every
    # viewer that links it) is self-contained. The asset is the single copy
    # both viewers used to carry.
    set(NEXIGEN_VIEWER_SPLASH_HEADER
        "${CMAKE_CURRENT_BINARY_DIR}/generated/nexigen_splash_asset.hpp")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
    file(READ "${NEXIGEN_VIEWER_COMMON_DIR}/assets/nexigen_splash.png" NX_SPLASH_HEX HEX)
    string(LENGTH "${NX_SPLASH_HEX}" NX_SPLASH_HEX_LENGTH)
    math(EXPR NX_SPLASH_SIZE "${NX_SPLASH_HEX_LENGTH} / 2")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," NX_SPLASH_BYTES "${NX_SPLASH_HEX}")
    file(WRITE "${NEXIGEN_VIEWER_SPLASH_HEADER}"
"// Generated from assets/nexigen_splash.png.\n"
"#pragma once\n"
"#include <array>\n"
"namespace nexigen::viewer::assets {\n"
"inline constexpr std::array<unsigned char, ${NX_SPLASH_SIZE}> kNexigenSplashPng{${NX_SPLASH_BYTES}};\n"
"}\n")
    target_include_directories(nexigen_viewer_common_ui PRIVATE
        "${CMAKE_CURRENT_BINARY_DIR}/generated")

    # Windowless GUI-part test: ImGui's style lives in the context, so the
    # theme palette is asserted without a display (the moved palette is the
    # behaviour the viewer smoke tests cannot see).
    add_executable(nexigen_viewer_common_ui_tests
        tests/viewer_common_ui_test.cpp)
    target_link_libraries(nexigen_viewer_common_ui_tests PRIVATE
        nexigen_viewer_common_ui)
    add_test(NAME nexigen_viewer_common_ui_tests
        COMMAND nexigen_viewer_common_ui_tests)
    set_tests_properties(nexigen_viewer_common_ui_tests PROPERTIES
        TIMEOUT 60 LABELS "tools;viewer-common;gui")
endif()
