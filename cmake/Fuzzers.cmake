# =============================================================================
# Optional libFuzzer harnesses (Clang only, not part of the default build).
# =============================================================================
if(NEXIGEN_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "❌ NEXIGEN_BUILD_FUZZERS requires Clang.")
    endif()
    function(nexigen_add_fuzzer name source)
        add_executable(${name} ${source} ${ARGN})
        target_link_libraries(${name} PRIVATE nexigen_options)
        target_compile_options(${name} PRIVATE -fsanitize=fuzzer,address -g -O1)
        target_link_options(${name} PRIVATE -fsanitize=fuzzer,address)
    endfunction()

    nexigen_add_fuzzer(nexigen_http_parse_fuzz tests/fuzz/http_parse_fuzz.cpp)

    nexigen_add_fuzzer(nexigen_eds_sdo_fuzz tests/fuzz/eds_sdo_fuzz.cpp)
    target_link_libraries(nexigen_eds_sdo_fuzz PRIVATE nexigen_canopen nexigen_hw_can)

    nexigen_add_fuzzer(nexigen_nxrec_reader_fuzz tests/fuzz/nxrec_reader_fuzz.cpp)
    target_link_libraries(nexigen_nxrec_reader_fuzz PRIVATE nexigen_recorder)

    nexigen_add_fuzzer(nexigen_settings_json_fuzz tests/fuzz/settings_json_fuzz.cpp)
    target_link_libraries(nexigen_settings_json_fuzz PRIVATE nexigen_chrono)

    nexigen_add_fuzzer(nexigen_schema_descriptor_fuzz
        tests/fuzz/schema_descriptor_fuzz.cpp)
    target_link_libraries(nexigen_schema_descriptor_fuzz PRIVATE nexigen_recorder)

    if(NEXIGEN_ENABLE_MCAP AND TARGET nx_mcap_export)
        nexigen_add_fuzzer(nexigen_mcap_chunk_fuzz
            tests/fuzz/mcap_chunk_fuzz.cpp tests/fuzz/mcap_impl.cpp)
        target_link_libraries(nexigen_mcap_chunk_fuzz PRIVATE
            nx_mcap_export Threads::Threads)
        # The MCAP reader is a third-party header that uses exceptions.
        target_compile_options(nexigen_mcap_chunk_fuzz PRIVATE -fexceptions)
        target_link_options(nexigen_mcap_chunk_fuzz PRIVATE -fexceptions)
    endif()
endif()

