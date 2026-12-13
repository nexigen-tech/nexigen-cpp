// Packaging smoke test (change json-out-of-line-wave-4): the sm vocabulary
// JSON pair is declared by the installed header and defined in the installed
// sm archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/sm/root_state.hpp>

int main() {
    using nexigen::sm::RootFG;

    nlohmann::json encoded;
    to_json(encoded, RootFG::Run);
    if (!encoded.is_string() || encoded.get<std::string>() != "Run") {
        std::fputs("sm to_json mismatch\n", stderr);
        return 1;
    }

    RootFG back = RootFG::Off;
    from_json(encoded, back);
    if (back != RootFG::Run) {
        std::fputs("sm from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != RootFG::Run) {
        std::fputs("sm hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed sm JSON consumer: ok\n");
    return 0;
}
