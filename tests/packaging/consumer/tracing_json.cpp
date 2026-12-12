// Packaging smoke test (change json-out-of-line-wave-2): the tracing
// vocabulary JSON pair is declared by the installed header and defined in the
// installed tracing archive. A consumer that serialises must link and resolve
// it from nexigen::tracing without any in-tree target.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/tracing/rotation_policy.hpp>

int main() {
    using nexigen::tracing::RotationPolicy;

    nlohmann::json encoded;
    to_json(encoded, RotationPolicy::Daily);
    if (!encoded.is_string() || encoded.get<std::string>() != "Daily") {
        std::fputs("tracing to_json mismatch\n", stderr);
        return 1;
    }

    RotationPolicy back = RotationPolicy::None;
    from_json(encoded, back);
    if (back != RotationPolicy::Daily) {
        std::fputs("tracing from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != RotationPolicy::Daily) {
        std::fputs("tracing hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed tracing JSON consumer: ok\n");
    return 0;
}
