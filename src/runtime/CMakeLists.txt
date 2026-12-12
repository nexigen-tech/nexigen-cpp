# nexigen::runtime — thread, worker, shard, ring and affinity primitives
# (change split-core-runtime, design D1/D3). The module sits at rank 1: it
# depends on `core` only, and every module that starts a worker or records
# through a ring ranks above it.
file(GLOB NEXIGEN_RUNTIME_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_runtime STATIC ${NEXIGEN_RUNTIME_SOURCES})
add_library(nexigen::runtime ALIAS nexigen_runtime)

target_include_directories(nexigen_runtime PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_runtime PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_runtime
    PUBLIC nexigen_core
    PRIVATE Threads::Threads)

target_sources(nexigen_runtime
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/runtime/affinity.hpp"
        "../../include/nexigen/runtime/shard_pool.hpp"
        "../../include/nexigen/runtime/spsc_ring_buffer.hpp"
        "../../include/nexigen/runtime/thread_management.hpp"
        "../../include/nexigen/runtime/thread_management_json.hpp"
        "../../include/nexigen/runtime/thread_spec_settings_json.hpp"
        "../../include/nexigen/runtime/worker_thread.hpp"
        "../../include/nexigen/runtime/worker_thread_format.hpp"
        "../../include/nexigen/runtime/worker_thread_json.hpp"
        "../../include/nexigen/runtime/worker_tuning.hpp"
)

nexigen_precompile(nexigen_runtime)
