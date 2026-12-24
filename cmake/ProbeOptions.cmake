# Opt-in probe build options (change nexigen-probe).
option(NEXIGEN_BUILD_PROBE "Build nexigen-probe L2 host probe" OFF)
option(NEXIGEN_BUILD_BRIDGE "Build nexigen-metrics-bridge probe client" OFF)
if(NEXIGEN_BUILD_PROBE AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_PROBE is supported on Linux only.")
endif()
if(NEXIGEN_BUILD_PROBE AND NOT NEXIGEN_BUILD_TOOLS)
    message(FATAL_ERROR "❌ NEXIGEN_BUILD_PROBE requires NEXIGEN_BUILD_TOOLS=ON.")
endif()
