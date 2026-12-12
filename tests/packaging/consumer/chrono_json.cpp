// Packaging smoke test (change json-out-of-line-modules): the chrono
// vocabulary JSON pair is declared by the installed header and defined in the
// installed chrono archive. A consumer that serialises must link and resolve it
// from nexigen::chrono without any in-tree target.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/time_domain.hpp>

int main() {
    using nexigen::chrono::TimeDomain;

    nlohmann::json encoded;
    to_json(encoded, TimeDomain::MonotonicRaw);
    if (!encoded.is_string() || encoded.get<std::string>() != "monotonic_raw") {
        std::fputs("chrono to_json mismatch\n", stderr);
        return 1;
    }

    TimeDomain back = TimeDomain::Realtime;
    from_json(encoded, back);
    if (back != TimeDomain::MonotonicRaw) {
        std::fputs("chrono from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != TimeDomain::MonotonicRaw) {
        std::fputs("chrono hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed chrono JSON consumer: ok\n");
    return 0;
}
