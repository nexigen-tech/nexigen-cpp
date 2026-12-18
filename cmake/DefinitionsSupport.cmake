# Definitions-support registry loader and install helper (ADR 0051).
#
# Reads cmake/definitions-support.tsv at configure time, validates every row
# against the source tree and fails closed on malformed data. The helper keeps
# definitions-support installation in one registry-driven place.
include_guard(GLOBAL)

set(_NEXIGEN_DEFINITIONS_SUPPORT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(_NEXIGEN_DEFINITIONS_SUPPORT_MANIFEST
    "${_NEXIGEN_DEFINITIONS_SUPPORT_ROOT}/cmake/definitions-support.tsv")
if(NOT EXISTS "${_NEXIGEN_DEFINITIONS_SUPPORT_MANIFEST}")
    message(FATAL_ERROR
        "definitions-support: manifest not found: ${_NEXIGEN_DEFINITIONS_SUPPORT_MANIFEST}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${_NEXIGEN_DEFINITIONS_SUPPORT_MANIFEST}")

file(STRINGS "${_NEXIGEN_DEFINITIONS_SUPPORT_MANIFEST}"
    _NEXIGEN_DEFINITIONS_SUPPORT_LINES ENCODING UTF-8)
set(_NEXIGEN_DEFINITIONS_SUPPORT_ROWS "")
set(_NEXIGEN_DEFINITIONS_SUPPORT_SEEN "")
set(_nexigen_definitions_support_first TRUE)

foreach(_line IN LISTS _NEXIGEN_DEFINITIONS_SUPPORT_LINES)
    string(STRIP "${_line}" _line_stripped)
    if(_line_stripped STREQUAL "")
        continue()
    endif()
    if(_nexigen_definitions_support_first)
        set(_nexigen_definitions_support_first FALSE)
        if(NOT _line STREQUAL "# header\tcom_mode\towner\tadr\treason")
            message(FATAL_ERROR
                "definitions-support: first non-empty line must be "
                "'# header<TAB>com_mode<TAB>owner<TAB>adr<TAB>reason'")
        endif()
        continue()
    endif()
    if(_line MATCHES "^#")
        continue()
    endif()

    string(REPLACE "\t" ";" _fields "${_line}")
    list(LENGTH _fields _field_count)
    if(NOT _field_count EQUAL 5)
        message(FATAL_ERROR
            "definitions-support: expected 5 tab-separated fields, got "
            "${_field_count} in '${_line}'")
    endif()
    list(GET _fields 0 _header)
    list(GET _fields 1 _com_mode)
    list(GET _fields 2 _owner)
    list(GET _fields 3 _adr)
    list(GET _fields 4 _reason)
    string(STRIP "${_header}" _header)
    string(STRIP "${_com_mode}" _com_mode)
    string(STRIP "${_owner}" _owner)
    string(STRIP "${_adr}" _adr)
    string(STRIP "${_reason}" _reason)

    if(_header STREQUAL "" OR _owner STREQUAL "")
        message(FATAL_ERROR
            "definitions-support: header and owner are required in '${_line}'")
    endif()
    if(_header MATCHES "^/" OR _header MATCHES "\\\\" OR _header MATCHES "\\.\\.")
        message(FATAL_ERROR
            "definitions-support: header '${_header}' must be a relative path "
            "without '..'")
    endif()
    if(NOT _header MATCHES "^nexigen/[^/]+/detail/.+\\.hpp$")
        message(FATAL_ERROR
            "definitions-support: header '${_header}' must match "
            "nexigen/<owner>/detail/...hpp")
    endif()
    string(REPLACE "/" ";" _header_parts "${_header}")
    list(GET _header_parts 1 _header_module)
    if(NOT _header_module STREQUAL _owner)
        message(FATAL_ERROR
            "definitions-support: header '${_header}' module '${_header_module}' "
            "does not match owner '${_owner}'")
    endif()
    if(NOT _com_mode STREQUAL "both" AND NOT _com_mode STREQUAL "com_only")
        message(FATAL_ERROR
            "definitions-support: unknown com_mode '${_com_mode}' for '${_header}' "
            "(expected both or com_only)")
    endif()
    if(NOT EXISTS "${_NEXIGEN_DEFINITIONS_SUPPORT_ROOT}/include/${_header}")
        message(FATAL_ERROR
            "definitions-support: header file not found: include/${_header}")
    endif()
    if(_reason STREQUAL "")
        message(FATAL_ERROR "definitions-support: reason is required for '${_header}'")
    endif()
    if(_adr STREQUAL "")
        message(FATAL_ERROR "definitions-support: adr is required for '${_header}'")
    endif()
    string(REPLACE "/" ";" _adr_tokens "${_adr}")
    foreach(_token IN LISTS _adr_tokens)
        if(NOT _token MATCHES "^[0-9][0-9][0-9][0-9]$")
            message(FATAL_ERROR
                "definitions-support: adr token '${_token}' must be four digits (NNNN)")
        endif()
        file(GLOB _adr_matches "${_NEXIGEN_DEFINITIONS_SUPPORT_ROOT}/docs/adr/${_token}-*.md")
        if(NOT _adr_matches)
            message(FATAL_ERROR
                "definitions-support: adr '${_token}' has no docs/adr/${_token}-*.md file")
        endif()
    endforeach()
    list(FIND _NEXIGEN_DEFINITIONS_SUPPORT_SEEN "${_header}" _seen_index)
    if(NOT _seen_index EQUAL -1)
        message(FATAL_ERROR "definitions-support: duplicate header '${_header}'")
    endif()
    list(APPEND _NEXIGEN_DEFINITIONS_SUPPORT_SEEN "${_header}")
    list(APPEND _NEXIGEN_DEFINITIONS_SUPPORT_ROWS "${_header}|${_com_mode}")
endforeach()

# Select absolute header paths for COM or NOCOM. Defaults to the configured
# NEXIGEN_ENABLE_COM mode when no explicit mode is supplied.
function(nexigen_definitions_support_headers out_var)
    if(ARGC GREATER 1)
        set(_mode "${ARGV1}")
    elseif(NEXIGEN_ENABLE_COM)
        set(_mode COM)
    else()
        set(_mode NOCOM)
    endif()
    if(NOT _mode STREQUAL "COM" AND NOT _mode STREQUAL "NOCOM")
        message(FATAL_ERROR "definitions-support: unknown selection mode '${_mode}'")
    endif()
    set(_headers "")
    foreach(_row IN LISTS _NEXIGEN_DEFINITIONS_SUPPORT_ROWS)
        string(REPLACE "|" ";" _row_cells "${_row}")
        list(GET _row_cells 0 _header)
        list(GET _row_cells 1 _row_mode)
        if(_row_mode STREQUAL "both" OR
           (_mode STREQUAL "COM" AND _row_mode STREQUAL "com_only"))
            list(APPEND _headers
                "${_NEXIGEN_DEFINITIONS_SUPPORT_ROOT}/include/${_header}")
        endif()
    endforeach()
    set(${out_var} "${_headers}" PARENT_SCOPE)
endfunction()

# Install exactly the registry rows allowed for the configured COM mode.
function(nexigen_install_definitions_support)
    if(_NEXIGEN_DEFINITIONS_SUPPORT_INSTALLED)
        return()
    endif()
    if(NOT DEFINED CMAKE_INSTALL_INCLUDEDIR OR CMAKE_INSTALL_INCLUDEDIR STREQUAL "")
        message(FATAL_ERROR
            "definitions-support: include(GNUInstallDirs) must run before "
            "nexigen_install_definitions_support()")
    endif()
    if(NEXIGEN_ENABLE_COM)
        set(_mode COM)
    else()
        set(_mode NOCOM)
    endif()
    nexigen_definitions_support_headers(_headers ${_mode})
    foreach(_header IN LISTS _headers)
        get_filename_component(_header_dir "${_header}" DIRECTORY)
        file(RELATIVE_PATH _relative_dir
            "${_NEXIGEN_DEFINITIONS_SUPPORT_ROOT}/include" "${_header_dir}")
        install(FILES "${_header}"
            DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/${_relative_dir}")
    endforeach()
    set(_NEXIGEN_DEFINITIONS_SUPPORT_INSTALLED TRUE PARENT_SCOPE)
endfunction()
