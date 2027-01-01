# nexigen_probe_protocol — shared tool-only protocol vocabulary, codecs and
# offline snapshot record framing (change nexigen-probe). Built when the probe
# or the bridge option is enabled; never installed; contains no privileged
# syscalls and no COM dependency.
set(NEXIGEN_PROBE_PROTOCOL_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(nexigen_probe_protocol STATIC
    src/probe_types_control.cpp
    src/probe_types_metrics.cpp
    src/probe_types_offline.cpp
    src/probe_codec_frame.cpp
    src/probe_codec_protocol.cpp
    src/probe_codec_metrics.cpp
    src/probe_codec_offline.cpp
    src/probe_auth.cpp)
add_library(nexigen::tools::probe::protocol ALIAS nexigen_probe_protocol)

target_include_directories(nexigen_probe_protocol PUBLIC
    $<BUILD_INTERFACE:${NEXIGEN_PROBE_PROTOCOL_DIR}/include>)
target_link_libraries(nexigen_probe_protocol PUBLIC nexigen_core)
target_compile_definitions(nexigen_probe_protocol PUBLIC
    JSON_NOEXCEPTION=1
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)

if(NEXIGEN_BUILD_TESTS)
    add_executable(nexigen_probe_protocol_tests
        tests/probe_protocol_test.cpp
        tests/probe_protocol_json_test.cpp
        tests/probe_protocol_codec_test.cpp
        tests/probe_protocol_support.hpp)
    target_link_libraries(nexigen_probe_protocol_tests PRIVATE
        nexigen_probe_protocol nexigen_core)
    target_include_directories(nexigen_probe_protocol_tests PRIVATE
        ${NEXIGEN_PROBE_PROTOCOL_DIR}/tests)
    add_test(NAME nexigen_probe_protocol_tests
        COMMAND nexigen_probe_protocol_tests)
    set_tests_properties(nexigen_probe_protocol_tests PROPERTIES
        TIMEOUT 120 LABELS "tools;probe;probe-protocol")
endif()
