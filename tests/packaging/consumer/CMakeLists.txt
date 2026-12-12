cmake_minimum_required(VERSION 3.25)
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

# Application facade consumers (change split-application): one built-in policy
# links against the library instantiation; one custom policy includes the
# definitions header and instantiates in this TU (change
# custom-policy-definitions).
if(TARGET nexigen::com)
    add_executable(nexigen_builtin_policy_consumer builtin_policy.cpp)
    target_link_libraries(nexigen_builtin_policy_consumer PRIVATE
        nexigen::app nexigen::logging nexigen::metrics nexigen::tracing nexigen::com)

    add_executable(nexigen_custom_policy_consumer custom_policy.cpp)
    target_link_libraries(nexigen_custom_policy_consumer PRIVATE
        nexigen::app nexigen::logging nexigen::metrics nexigen::tracing nexigen::com)
endif()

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
