// Packaging smoke test (change json-out-of-line-wave-3): the phm vocabulary
// JSON pair is declared by the installed header and defined in the installed
// phm archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/phm/fault_kind.hpp>

int main() {
    using nexigen::phm::FaultKind;

    nlohmann::json encoded;
    to_json(encoded, FaultKind::AliveFailure);
    if (!encoded.is_string() || encoded.get<std::string>() != "AliveFailure") {
        std::fputs("phm to_json mismatch\n", stderr);
        return 1;
    }

    FaultKind back = FaultKind::UnknownGroup;
    from_json(encoded, back);
    if (back != FaultKind::AliveFailure) {
        std::fputs("phm from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != FaultKind::AliveFailure) {
        std::fputs("phm hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed phm JSON consumer: ok\n");
    return 0;
}
