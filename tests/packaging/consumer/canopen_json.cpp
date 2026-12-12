// Packaging smoke test (change json-out-of-line-modules): the canopen
// vocabulary JSON pair is declared by the installed header and defined in the
// installed canopen archive. A consumer that serialises must link and resolve
// it from nexigen::canopen without any in-tree target.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/canopen/nmt_state.hpp>

int main() {
    using nexigen::canopen::NmtState;

    nlohmann::json encoded;
    to_json(encoded, NmtState::Operational);
    if (!encoded.is_string() || encoded.get<std::string>() != "Operational") {
        std::fputs("canopen to_json mismatch\n", stderr);
        return 1;
    }

    NmtState back = NmtState::Unknown;
    from_json(encoded, back);
    if (back != NmtState::Operational) {
        std::fputs("canopen from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != NmtState::Operational) {
        std::fputs("canopen hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed canopen JSON consumer: ok\n");
    return 0;
}
