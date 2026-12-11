# target_link_libraries(nexigen_high PUBLIC nexigen_bogus)
target_link_libraries(nexigen_high
    # build-tree dependencies
    PUBLIC nexigen_core   # the base
    PRIVATE nexigen_low)
