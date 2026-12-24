#include <cstdio>

#include "probe_test_support.hpp"

namespace probe_test {
void run_cli_tests();
} // namespace probe_test

int main() {
    probe_test::run_cli_tests();
    if (probe_test::failures != 0) {
        std::fprintf(stderr, "%d checks failed\n", probe_test::failures);
        return 1;
    }
    std::printf("nexigen_probe_cli_tests: all checks passed\n");
    return 0;
}
