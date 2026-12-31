cmake_minimum_required(VERSION 3.28)
project(nexigen_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(nexigen 0.1 CONFIG REQUIRED)

add_executable(nexigen_consumer main.cpp)
target_link_libraries(nexigen_consumer PRIVATE
    nexigen::logging nexigen::metrics nexigen::recorder)

# Compiled JSON definitions (change json-out-of-line-core): the pair is
# declared by the installed header and defined in the core archive, so this
# consumer links nexigen::core and calls it through ADL.
add_executable(nexigen_error_code_json_consumer error_code_json.cpp)
target_link_libraries(nexigen_error_code_json_consumer PRIVATE nexigen::core)

# Module vocabulary consumers (change json-out-of-line-modules): one per
# converted module, each calls a pair declared by the installed header and
# defined in that module's archive.
add_executable(nexigen_exec_json_consumer exec_json.cpp)
target_link_libraries(nexigen_exec_json_consumer PRIVATE nexigen::exec)

add_executable(nexigen_chrono_json_consumer chrono_json.cpp)
target_link_libraries(nexigen_chrono_json_consumer PRIVATE nexigen::chrono)

add_executable(nexigen_canopen_json_consumer canopen_json.cpp)
target_link_libraries(nexigen_canopen_json_consumer PRIVATE nexigen::canopen)

# Wave-2 module vocabulary consumers (change json-out-of-line-wave-2): one per
# converted module, each calls a pair declared by the installed header and
# defined in that module's archive.
add_executable(nexigen_tracing_json_consumer tracing_json.cpp)
target_link_libraries(nexigen_tracing_json_consumer PRIVATE nexigen::tracing)

add_executable(nexigen_metrics_json_consumer metrics_json.cpp)
target_link_libraries(nexigen_metrics_json_consumer PRIVATE nexigen::metrics)

add_executable(nexigen_app_json_consumer app_json.cpp)
target_link_libraries(nexigen_app_json_consumer PRIVATE nexigen::app)

if(TARGET nexigen::synchro)
    add_executable(nexigen_synchro_json_consumer synchro_json.cpp)
    target_link_libraries(nexigen_synchro_json_consumer PRIVATE nexigen::synchro)
endif()

# Wave-3 module vocabulary consumers (change json-out-of-line-wave-3): one per
# converted module, each calls a pair declared by the installed header and
# defined in that module's archive.
add_executable(nexigen_contracts_json_consumer contracts_json.cpp)
target_link_libraries(nexigen_contracts_json_consumer PRIVATE nexigen::contracts)

add_executable(nexigen_hw_json_consumer hw_json.cpp)
target_link_libraries(nexigen_hw_json_consumer PRIVATE nexigen::wire)

add_executable(nexigen_recorder_json_consumer recorder_json.cpp)
target_link_libraries(nexigen_recorder_json_consumer PRIVATE nexigen::recorder)

add_executable(nexigen_logging_json_consumer logging_json.cpp)
target_link_libraries(nexigen_logging_json_consumer PRIVATE nexigen::logging)

if(TARGET nexigen::phm)
    add_executable(nexigen_phm_json_consumer phm_json.cpp)
    target_link_libraries(nexigen_phm_json_consumer PRIVATE nexigen::phm)
endif()

# Wave-4 module vocabulary consumers (change json-out-of-line-wave-4): one per
# converted module, each calls a pair declared by the installed header and
# defined in that module's archive.
add_executable(nexigen_core_json_consumer core_json.cpp)
target_link_libraries(nexigen_core_json_consumer PRIVATE nexigen::core)

add_executable(nexigen_runtime_json_consumer runtime_json.cpp)
target_link_libraries(nexigen_runtime_json_consumer PRIVATE nexigen::runtime)

add_executable(nexigen_diagnostics_json_consumer diagnostics_json.cpp)
target_link_libraries(nexigen_diagnostics_json_consumer PRIVATE nexigen::diagnostics)

if(TARGET nexigen::sm)
    add_executable(nexigen_sm_json_consumer sm_json.cpp)
    target_link_libraries(nexigen_sm_json_consumer PRIVATE nexigen::sm)
endif()

# Application facade consumers (change split-application): one built-in policy
# links against the library instantiation; one custom policy includes the
# definitions header and instantiates in this TU (change
# custom-policy-definitions).
if(TARGET nexigen::com)
    add_executable(nexigen_com_seam_consumer com_seam.cpp)
    target_link_libraries(nexigen_com_seam_consumer PRIVATE nexigen::com)
    if(DEFINED NEXIGEN_EXPECT_STUB AND NEXIGEN_EXPECT_STUB)
        target_compile_definitions(nexigen_com_seam_consumer PRIVATE
            NEXIGEN_CONSUMER_EXPECT_STUB=1)
    endif()

    add_executable(nexigen_builtin_policy_consumer builtin_policy.cpp)
    target_link_libraries(nexigen_builtin_policy_consumer PRIVATE
        nexigen::app nexigen::logging nexigen::metrics nexigen::tracing nexigen::com)

    add_executable(nexigen_custom_policy_consumer custom_policy.cpp)
    target_link_libraries(nexigen_custom_policy_consumer PRIVATE
        nexigen::app nexigen::logging nexigen::metrics nexigen::tracing nexigen::com)
endif()

# Custom TelemetryCore policy consumer (change decompose-exec): links the
# installed package's definitions support in both COM modes.
add_executable(nexigen_telemetry_core_custom_consumer telemetry_core_custom.cpp)
target_link_libraries(nexigen_telemetry_core_custom_consumer PRIVATE
    nexigen::app nexigen::logging nexigen::metrics nexigen::tracing)

# Installed Meter definitions-support consumer (change
# metrics-meter-compile-surface): creates instruments through the installed
# metrics/detail/meter_impl.hpp in both COM modes.
add_executable(nexigen_metrics_meter_consumer metrics_meter.cpp)
target_link_libraries(nexigen_metrics_meter_consumer PRIVATE nexigen::metrics)

# JSON-free vocabulary consumer (change slim-result-header): compile a TU that
# includes only error_code.hpp with no nlohmann directory on its include line.
get_target_property(_nexigen_core_includes nexigen::core INTERFACE_INCLUDE_DIRECTORIES)
set(_error_code_includes "")
foreach(_dir IN LISTS _nexigen_core_includes)
    if(NOT _dir MATCHES "nlohmann")
        list(APPEND _error_code_includes "${_dir}")
    endif()
endforeach()

add_executable(nexigen_error_code_consumer error_code_only.cpp)
target_include_directories(nexigen_error_code_consumer PRIVATE ${_error_code_includes})
target_compile_features(nexigen_error_code_consumer PRIVATE cxx_std_23)
