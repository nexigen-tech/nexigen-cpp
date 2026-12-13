// Packaging smoke test (change json-out-of-line-wave-4): the runtime thread
// JSON pair is declared by the installed header and defined in the installed
// runtime archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/runtime/thread_management_json.hpp>

int main() {
    using nexigen::runtime::ThreadApplyMode;

    nlohmann::json encoded;
    to_json(encoded, ThreadApplyMode::Required);
    if (!encoded.is_string() || encoded.get<std::string>() != "required") {
        std::fputs("runtime to_json mismatch\n", stderr);
        return 1;
    }

    ThreadApplyMode back = ThreadApplyMode::BestEffort;
    from_json(encoded, back);
    if (back != ThreadApplyMode::Required) {
        std::fputs("runtime from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != ThreadApplyMode::Required) {
        std::fputs("runtime hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed runtime JSON consumer: ok\n");
    return 0;
}
