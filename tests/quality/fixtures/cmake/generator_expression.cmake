target_link_libraries(nexigen_core INTERFACE
    $<BUILD_INTERFACE:nexigen_options>
    $<BUILD_INTERFACE:nlohmann_json::nlohmann_json>
    Threads::Threads)
