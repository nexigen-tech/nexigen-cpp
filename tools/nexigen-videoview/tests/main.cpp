// nexigen-videoview — headless test entry point (change video-streams).
#include <cstdio>

#include "suite.hpp"

int main() {
    nexigen::videoview::tests::test_cli();
    nexigen::videoview::tests::test_model();
    nexigen::videoview::tests::test_pane_list();
    nexigen::videoview::tests::test_resources();
    std::printf("videoview tests: %d checks, %d failed\n", nexigen::videoview::tests::g_checks,
                nexigen::videoview::tests::g_failures);
    return nexigen::videoview::tests::g_failures == 0 ? 0 : 1;
}
