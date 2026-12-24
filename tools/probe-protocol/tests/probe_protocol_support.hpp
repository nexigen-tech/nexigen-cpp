// Shared assertion helper for nexigen-probe protocol tests.
#pragma once

#include <cstdio>

namespace probe_protocol_test {

inline int failures = 0;

inline void check(bool condition, const char* text, int line) {
    if (!condition) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, text);
        ++failures;
    }
}

} // namespace probe_protocol_test

#define NX_CHECK(condition) ::probe_protocol_test::check((condition), #condition, __LINE__)
