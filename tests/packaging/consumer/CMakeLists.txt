cmake_minimum_required(VERSION 3.25)
project(nexigen_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(nexigen 0.1 CONFIG REQUIRED)

add_executable(nexigen_consumer main.cpp)
target_link_libraries(nexigen_consumer PRIVATE
    nexigen::logging nexigen::metrics nexigen::recorder)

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
