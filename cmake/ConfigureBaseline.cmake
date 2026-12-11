# Deterministic dump of the configured library targets for the module-surface
# equivalence check. Enabled only when NEXIGEN_CONFIGURE_BASELINE names an
# output file, so a normal configure writes nothing.
#
# The dump is a tab-separated table:
#   target <TAB> TYPE <TAB> property <TAB> value1;value2;...
# Paths under the source and build trees are normalised so a fixture stays
# stable across build directories.

function(_nexigen_collect_build_targets directory out_var)
    get_property(targets DIRECTORY "${directory}" PROPERTY BUILDSYSTEM_TARGETS)
    set(collected ${${out_var}} ${targets})
    get_property(subdirectories DIRECTORY "${directory}" PROPERTY SUBDIRECTORIES)
    foreach(subdirectory IN LISTS subdirectories)
        _nexigen_collect_build_targets("${subdirectory}" collected)
    endforeach()
    set(${out_var} ${collected} PARENT_SCOPE)
endfunction()

function(nexigen_write_configure_baseline output)
    _nexigen_collect_build_targets("${CMAKE_SOURCE_DIR}" all_targets)
    list(REMOVE_DUPLICATES all_targets)
    list(SORT all_targets)
    set(properties
        SOURCES
        INCLUDE_DIRECTORIES
        COMPILE_DEFINITIONS
        COMPILE_OPTIONS
        LINK_LIBRARIES
        INTERFACE_LINK_LIBRARIES
        INTERFACE_INCLUDE_DIRECTORIES
        INTERFACE_COMPILE_DEFINITIONS
        INTERFACE_COMPILE_OPTIONS
        PRECOMPILE_HEADERS
        INTERFACE_PRECOMPILE_HEADERS)
    set(lines "# target\ttype\tproperty\tvalue")
    foreach(target IN LISTS all_targets)
        if(NOT target MATCHES "^nexigen_")
            continue()
        endif()
        get_target_property(target_type ${target} TYPE)
        if(NOT target_type MATCHES "LIBRARY$")
            continue()
        endif()
        foreach(property IN LISTS properties)
            get_target_property(value ${target} ${property})
            if(NOT value)
                set(value "")
            endif()
            if(value)
                string(REPLACE "${CMAKE_SOURCE_DIR}" "\${SOURCE}" value "${value}")
                string(REPLACE "${CMAKE_BINARY_DIR}" "\${BUILD}" value "${value}")
                # The file is line-oriented; a property's list separator must
                # not be confused with a line separator.
                string(REPLACE ";" "," value "${value}")
            endif()
            list(APPEND lines "${target}\t${target_type}\t${property}\t${value}")
        endforeach()
    endforeach()
    string(REPLACE ";" "\n" rendered "${lines}")
    file(WRITE "${output}" "${rendered}\n")
    message(STATUS "🧾 configure baseline written to ${output}")
endfunction()
