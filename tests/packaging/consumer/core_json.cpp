// Packaging smoke test (change json-out-of-line-wave-4): the core identity
// JSON pair is declared by the installed header and defined in the installed
// core archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/core/app_id.hpp>

int main() {
    using nexigen::core::AppId;

    const auto created = AppId::create("CONSUMER");
    if (!created.has_value()) {
        std::fputs("AppId::create failed\n", stderr);
        return 1;
    }

    nlohmann::json encoded;
    to_json(encoded, *created);
    if (!encoded.is_string() || encoded.get<std::string>() != "CONSUMER") {
        std::fputs("core to_json mismatch\n", stderr);
        return 1;
    }

    AppId back{};
    from_json(encoded, back);
    if (back != *created) {
        std::fputs("core from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != *created) {
        std::fputs("core hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed core JSON consumer: ok\n");
    return 0;
}
