// Split tests for nexigen::logging::detail bounded-text helpers
// (change dedupe-logging-internals-and-sync-docs, task 1.1 / design D1).

#include "logging_test_support.hpp"

#include <nexigen/logging/detail/fixed_text.hpp>

namespace {

namespace text = nexigen::logging::detail;

// --- fixed-text suite: required/optional validation and truncating copy.
void test_valid_required_text() {
    NX_CHECK(!text::valid_required_text("", 8U));
    NX_CHECK(text::valid_required_text("abc", 8U));
    NX_CHECK(text::valid_required_text("abcdefgh", 8U));   // exactly at the limit
    NX_CHECK(!text::valid_required_text("abcdefghi", 8U)); // one over the limit

    const char with_nul[] = {'a', 'b', '\0', 'c'};
    NX_CHECK(!text::valid_required_text(std::string_view(with_nul, sizeof(with_nul)), 8U));
}

void test_valid_optional_text() {
    NX_CHECK(text::valid_optional_text("", 8U)); // emptiness is allowed
    NX_CHECK(text::valid_optional_text("abcdefgh", 8U));
    NX_CHECK(!text::valid_optional_text("abcdefghi", 8U));

    const char with_nul[] = {'a', '\0', 'b'};
    NX_CHECK(!text::valid_optional_text(std::string_view(with_nul, sizeof(with_nul)), 8U));
}

void test_copy_into() {
    // Short input is copied verbatim and NUL-terminated.
    {
        char dst[8];
        std::memset(dst, 'X', sizeof(dst));
        std::size_t len = 99U;
        text::copy_into("abc", dst, len);
        NX_CHECK(len == 3U);
        NX_CHECK(std::memcmp(dst, "abc\0", 4U) == 0);
    }
    // Long input truncates to N - 1 bytes and NUL-terminates at N - 1.
    {
        char dst[5];
        std::memset(dst, 'X', sizeof(dst));
        std::size_t len = 99U;
        text::copy_into("abcdefgh", dst, len);
        NX_CHECK(len == 4U);
        NX_CHECK(std::memcmp(dst, "abcd\0", 5U) == 0);
        NX_CHECK(dst[4] == '\0');
    }
    // Exact-capacity input keeps the trailing terminator slot free.
    {
        char dst[4];
        std::memset(dst, 'X', sizeof(dst));
        std::size_t len = 99U;
        text::copy_into("abc", dst, len);
        NX_CHECK(len == 3U);
        NX_CHECK(dst[3] == '\0');
    }
    // Empty input writes only the terminator.
    {
        char dst[4];
        std::memset(dst, 'X', sizeof(dst));
        std::size_t len = 99U;
        text::copy_into("", dst, len);
        NX_CHECK(len == 0U);
        NX_CHECK(dst[0] == '\0');
    }
}

} // namespace

void suite_fixed_text() {
    run_suite("fixed_text_required", test_valid_required_text);
    run_suite("fixed_text_optional", test_valid_optional_text);
    run_suite("fixed_text_copy_into", test_copy_into);
}
