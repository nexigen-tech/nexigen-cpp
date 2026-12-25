add_library(nexigen_state_client STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/../state/state_client.cpp")
target_include_directories(nexigen_state_client PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_state_client PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_state_client PUBLIC nexigen_exec nexigen_com nexigen_recorder)

target_sources(nexigen_state_client
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../../include/nexigen/exec/state/state_client.hpp"
)
target_sources(nexigen_state_client
    PRIVATE
        "../../../include/nexigen/exec/state/detail/state_client_helpers.hpp"
)
nexigen_precompile(nexigen_state_client)
