#include <cstdio>

#include "probe_protocol_support.hpp"

namespace probe_protocol_test {
void run_json_tests();
void run_codec_tests();
} // namespace probe_protocol_test

int main() {
    probe_protocol_test::run_json_tests();
    probe_protocol_test::run_codec_tests();
    if (probe_protocol_test::failures != 0) {
        std::fprintf(stderr, "%d checks failed\n", probe_protocol_test::failures);
        return 1;
    }
    std::printf("nexigen_probe_protocol_tests: all checks passed\n");
    return 0;
}
