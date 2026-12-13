// Packaging smoke test (change json-out-of-line-wave-3): the contracts
// vocabulary JSON pair is declared by the installed header and defined in the
// installed contracts archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/contracts/app_state.hpp>

int main() {
    using nexigen::contracts::AppState;

    nlohmann::json encoded;
    to_json(encoded, AppState::Running);
    if (!encoded.is_string() || encoded.get<std::string>() != "running") {
        std::fputs("contracts to_json mismatch\n", stderr);
        return 1;
    }

    AppState back = AppState::Unknown;
    from_json(encoded, back);
    if (back != AppState::Running) {
        std::fputs("contracts from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != AppState::Running) {
        std::fputs("contracts hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed contracts JSON consumer: ok\n");
    return 0;
}
