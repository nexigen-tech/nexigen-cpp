# Opt-in probe and metrics-bridge build options (change nexigen-probe,
# nexigen-metrics-bridge).
option(NEXIGEN_BUILD_PROBE "Build nexigen-probe L2 host probe" OFF)
option(NEXIGEN_BUILD_BRIDGE "Build nexigen-metrics-bridge (Linux/COM-only, default ON)" ON)

if(NEXIGEN_BUILD_PROBE AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_PROBE is supported on Linux only.")
endif()
if(NEXIGEN_BUILD_PROBE AND NOT NEXIGEN_BUILD_TOOLS)
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_PROBE requires NEXIGEN_BUILD_TOOLS=ON.")
endif()
if(NEXIGEN_BUILD_BRIDGE AND
   (NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT NEXIGEN_ENABLE_COM OR NOT NEXIGEN_BUILD_TOOLS))
    message(STATUS "nexigen-metrics-bridge disabled (requires Linux, COM and tools)")
    set(NEXIGEN_BUILD_BRIDGE OFF CACHE BOOL
        "Build nexigen-metrics-bridge (Linux/COM-only, default ON)" FORCE)
endif()

# Read-only observability console (change nexigen-observe): Linux/COM-only.
set(_observe_default OFF)
if(NEXIGEN_ENABLE_COM AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_observe_default ON)
endif()
option(NEXIGEN_BUILD_OBSERVE "Build the nexigen-observe read-only console" ${_observe_default})
if(NEXIGEN_BUILD_OBSERVE AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "NEXIGEN_BUILD_OBSERVE is supported on Linux only.")
endif()
if(NEXIGEN_BUILD_OBSERVE AND NOT NEXIGEN_ENABLE_COM)
    message(FATAL_ERROR "NEXIGEN_BUILD_OBSERVE requires NEXIGEN_ENABLE_COM=ON.")
endif()
if(NEXIGEN_BUILD_OBSERVE AND NOT NEXIGEN_BUILD_TOOLS)
    message(FATAL_ERROR "NEXIGEN_BUILD_OBSERVE requires NEXIGEN_BUILD_TOOLS=ON.")
endif()
