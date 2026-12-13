// Packaging smoke test (change json-out-of-line-wave-3): the recorder
// vocabulary JSON pair is declared by the installed header and defined in the
// installed recorder archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/recorder/recorder_types.hpp>

int main() {
    using nexigen::recorder::RecorderFormat;

    nlohmann::json encoded;
    to_json(encoded, RecorderFormat::Raw);
    if (!encoded.is_string() || encoded.get<std::string>() != "Raw") {
        std::fputs("recorder to_json mismatch\n", stderr);
        return 1;
    }

    RecorderFormat back = RecorderFormat::Raw;
    from_json(encoded, back);
    if (back != RecorderFormat::Raw) {
        std::fputs("recorder from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != RecorderFormat::Raw) {
        std::fputs("recorder hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed recorder JSON consumer: ok\n");
    return 0;
}
