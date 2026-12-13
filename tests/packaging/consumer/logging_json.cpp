// Packaging smoke test (change json-out-of-line-wave-3): the logging
// vocabulary JSON pair is declared by the installed header and defined in the
// installed logging archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/logging/rotation_schedule.hpp>

int main() {
    using nexigen::logging::RotationSchedule;

    nlohmann::json encoded;
    to_json(encoded, RotationSchedule::Daily);
    if (!encoded.is_string() || encoded.get<std::string>() != "daily") {
        std::fputs("logging to_json mismatch\n", stderr);
        return 1;
    }

    RotationSchedule back = RotationSchedule::None;
    from_json(encoded, back);
    if (back != RotationSchedule::Daily) {
        std::fputs("logging from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != RotationSchedule::Daily) {
        std::fputs("logging hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed logging JSON consumer: ok\n");
    return 0;
}
