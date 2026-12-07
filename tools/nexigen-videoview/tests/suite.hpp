// nexigen-videoview — shared headless test harness (change video-streams).
#pragma once

#include <cstdio>

namespace nexigen::videoview::tests {

inline int g_checks = 0;
inline int g_failures = 0;

} // namespace nexigen::videoview::tests

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++nexigen::videoview::tests::g_checks;                                                     \
        if (!(__VA_ARGS__)) {                                                                      \
            ++nexigen::videoview::tests::g_failures;                                               \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

namespace nexigen::videoview::tests {

void test_cli();
void test_model();
void test_pane_list();
void test_resources();

} // namespace nexigen::videoview::tests
