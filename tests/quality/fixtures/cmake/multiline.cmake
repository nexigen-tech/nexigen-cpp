target_link_libraries(nexigen_high
    PUBLIC nexigen_core nexigen_low
    PRIVATE Threads::Threads)
