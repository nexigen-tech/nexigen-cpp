// Packaging smoke test (change json-out-of-line-modules): the exec vocabulary
// JSON pair is declared by the installed header and defined in the installed
// exec archive. A consumer that serialises must link and resolve it from
// nexigen::exec without any in-tree target.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/exec/process/process_state.hpp>

int main() {
    using nexigen::exec::ProcessState;

    nlohmann::json encoded;
    to_json(encoded, ProcessState::Running);
    if (!encoded.is_string() || encoded.get<std::string>() != "running") {
        std::fputs("exec to_json mismatch\n", stderr);
        return 1;
    }

    ProcessState back = ProcessState::Idle;
    from_json(encoded, back);
    if (back != ProcessState::Running) {
        std::fputs("exec from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != ProcessState::Running) {
        std::fputs("exec hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed exec JSON consumer: ok\n");
    return 0;
}
