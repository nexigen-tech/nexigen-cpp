// Packaging smoke test (change json-out-of-line-wave-2): the synchro
// vocabulary JSON pair is declared by the installed header and defined in the
// installed synchro archive. The module is COM-gated, so the target only
// exists in a COM package.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/synchro/late_event_policy.hpp>

int main() {
    using nexigen::synchro::LateEventPolicy;

    nlohmann::json encoded;
    to_json(encoded, LateEventPolicy::DeliverWithFlag);
    if (!encoded.is_string() || encoded.get<std::string>() != "DeliverWithFlag") {
        std::fputs("synchro to_json mismatch\n", stderr);
        return 1;
    }

    LateEventPolicy back = LateEventPolicy::DropAndWarn;
    from_json(encoded, back);
    if (back != LateEventPolicy::DeliverWithFlag) {
        std::fputs("synchro from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != LateEventPolicy::DeliverWithFlag) {
        std::fputs("synchro hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed synchro JSON consumer: ok\n");
    return 0;
}
