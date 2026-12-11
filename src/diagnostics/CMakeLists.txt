file(GLOB NEXIGEN_DIAGNOSTICS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
if(NOT NEXIGEN_DIAGNOSTICS_SOURCES)
    set(NEXIGEN_DIAGNOSTICS_PLACEHOLDER
        "${CMAKE_CURRENT_BINARY_DIR}/diagnostics_scaffold.cpp")
    file(WRITE "${NEXIGEN_DIAGNOSTICS_PLACEHOLDER}"
"// nexigen::diagnostics scaffolding placeholder: exists only while src/diagnostics/\n"
"// holds no real cold-path units; removed from the build automatically once\n"
"// the first src/diagnostics/*.cpp lands (glob is CONFIGURE_DEPENDS).\n"
"namespace nexigen::diagnostics { extern const bool scaffolded = true; }\n")
    list(APPEND NEXIGEN_DIAGNOSTICS_SOURCES "${NEXIGEN_DIAGNOSTICS_PLACEHOLDER}")
endif()

add_library(nexigen_diagnostics STATIC ${NEXIGEN_DIAGNOSTICS_SOURCES})
add_library(nexigen::diagnostics ALIAS nexigen_diagnostics)

target_include_directories(nexigen_diagnostics PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(nexigen_diagnostics PUBLIC nexigen_core nexigen_chrono)

target_sources(nexigen_diagnostics
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/diagnostics/lap_snapshot.hpp"
        "../../include/nexigen/diagnostics/out_ref_sink.hpp"
        "../../include/nexigen/diagnostics/scoped_stopwatch.hpp"
        "../../include/nexigen/diagnostics/stopwatch.hpp"
        "../../include/nexigen/diagnostics/stopwatch_state.hpp"
)
nexigen_precompile(nexigen_diagnostics)
