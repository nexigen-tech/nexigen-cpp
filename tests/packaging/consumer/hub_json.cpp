// Packaging smoke test (change json-out-of-line-wave-3): the hub vocabulary
// JSON pair is declared by the installed header and defined in the installed
// hub archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/hub/stream_kind.hpp>

int main() {
    using nexigen::hub::StreamKind;

    nlohmann::json encoded;
    to_json(encoded, StreamKind::Metrics);
    if (!encoded.is_string() || encoded.get<std::string>() != "metrics") {
        std::fputs("hub to_json mismatch\n", stderr);
        return 1;
    }

    StreamKind back = StreamKind::App;
    from_json(encoded, back);
    if (back != StreamKind::Metrics) {
        std::fputs("hub from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != StreamKind::Metrics) {
        std::fputs("hub hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed hub JSON consumer: ok\n");
    return 0;
}
