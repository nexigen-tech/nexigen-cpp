// Packaging smoke test (change json-out-of-line-wave-2): the app vocabulary
// JSON pair is declared by the installed header and defined in the installed
// app archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/app/time_base_mode.hpp>

int main() {
    using nexigen::app::TimeBaseMode;

    nlohmann::json encoded;
    to_json(encoded, TimeBaseMode::Embedded);
    if (!encoded.is_string() || encoded.get<std::string>() != "embedded") {
        std::fputs("app to_json mismatch\n", stderr);
        return 1;
    }

    TimeBaseMode back = TimeBaseMode::External;
    from_json(encoded, back);
    if (back != TimeBaseMode::Embedded) {
        std::fputs("app from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != TimeBaseMode::Embedded) {
        std::fputs("app hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed app JSON consumer: ok\n");
    return 0;
}
