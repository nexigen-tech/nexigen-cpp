// Packaging smoke test (change json-out-of-line-wave-4): the diagnostics
// vocabulary JSON pair is declared by the installed header and defined in the
// installed diagnostics archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/diagnostics/stopwatch_state.hpp>

int main() {
    using nexigen::diagnostics::StopwatchState;

    nlohmann::json encoded;
    to_json(encoded, StopwatchState::Running);
    if (!encoded.is_string() || encoded.get<std::string>() != "Running") {
        std::fputs("diagnostics to_json mismatch\n", stderr);
        return 1;
    }

    StopwatchState back = StopwatchState::Idle;
    from_json(encoded, back);
    if (back != StopwatchState::Running) {
        std::fputs("diagnostics from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != StopwatchState::Running) {
        std::fputs("diagnostics hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed diagnostics JSON consumer: ok\n");
    return 0;
}
