# nexigen_can_tool_support — shared tool-only CAN helpers (change
# can-client-to-tools). Added from the top-level CMakeLists.txt before tests,
# independently of NEXIGEN_BUILD_TOOLS, so the options parser test builds in a
# COM-free, tools-off tree. The target is not installed.

add_library(nexigen_can_tool_support STATIC
    src/can_tool_options.cpp
    src/eds_binding.cpp)
add_library(nexigen::tools::can ALIAS nexigen_can_tool_support)

target_include_directories(nexigen_can_tool_support PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(nexigen_can_tool_support PUBLIC
    nexigen_core nexigen_hw_can nexigen_wire)
if(NEXIGEN_ENABLE_COM)
    target_link_libraries(nexigen_can_tool_support PUBLIC
        nexigen_app nexigen_com nexigen_hw_can_com)
endif()
