# Pinned-host latency measurement (change latency-baseline).
#
# The opt-in switch is declared in its own module because the root CMakeLists
# has a line budget. The benchmark tree is added after the production modules
# exist so `nexigen-latency` can link the shipped libraries; default builds,
# installed artifacts and the production target set stay unchanged.
option(NEXIGEN_BUILD_LATENCY_BENCHMARKS
    "Build the opt-in pinned-host latency benchmark (five scenarios)" OFF)

# Add the opt-in tree after the production modules exist (called near the end
# of the root file so `nexigen-latency` can link the shipped libraries).
function(nexigen_add_latency_benchmarks)
    if(NEXIGEN_BUILD_LATENCY_BENCHMARKS)
        add_subdirectory(benchmarks/latency)
    endif()
endfunction()
