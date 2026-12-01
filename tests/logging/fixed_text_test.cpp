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

void test_utf8_safe_prefix() {
    // ASCII is cut at the byte limit.
    NX_CHECK(text::utf8_safe_prefix("abcdef", 3U) == 3U);
    NX_CHECK(text::utf8_safe_prefix("abcdef", 0U) == 0U);
    NX_CHECK(text::utf8_safe_prefix("abcdef", 6U) == 6U); // exactly filled
    NX_CHECK(text::utf8_safe_prefix("abcdef", 99U) == 6U);
    NX_CHECK(text::utf8_safe_prefix("", 0U) == 0U);

    // Two-byte code point ("é" = C3 A9): a cut inside it backs off to the "a".
    constexpr std::string_view two_byte = "a\xC3\xA9";
    NX_CHECK(text::utf8_safe_prefix(two_byte, 1U) == 1U);
    NX_CHECK(text::utf8_safe_prefix(two_byte, 2U) == 1U);
    NX_CHECK(text::utf8_safe_prefix(two_byte, 3U) == 3U);

    // Three-byte code point ("€" = E2 82 AC).
    constexpr std::string_view three_byte = "a\xE2\x82\xAC";
    NX_CHECK(text::utf8_safe_prefix(three_byte, 1U) == 1U);
    NX_CHECK(text::utf8_safe_prefix(three_byte, 2U) == 1U);
    NX_CHECK(text::utf8_safe_prefix(three_byte, 3U) == 1U);
    NX_CHECK(text::utf8_safe_prefix(three_byte, 4U) == 4U);

    // Four-byte code point ("😀" = F0 9F 98 80).
    constexpr std::string_view four_byte = "a\xF0\x9F\x98\x80";
    NX_CHECK(text::utf8_safe_prefix(four_byte, 1U) == 1U);
    NX_CHECK(text::utf8_safe_prefix(four_byte, 2U) == 1U);
    NX_CHECK(text::utf8_safe_prefix(four_byte, 3U) == 1U);
    NX_CHECK(text::utf8_safe_prefix(four_byte, 4U) == 1U);
    NX_CHECK(text::utf8_safe_prefix(four_byte, 5U) == 5U);

    // A completely filled buffer that itself ends mid-sequence trims the
    // incomplete trailing code point.
    constexpr std::string_view filled_two = "a\xC3";
    NX_CHECK(text::utf8_safe_prefix(filled_two, filled_two.size()) == 1U);
    constexpr std::string_view filled_three = "a\xE2\x82";
    NX_CHECK(text::utf8_safe_prefix(filled_three, filled_three.size()) == 1U);
    constexpr std::string_view filled_four = "a\xF0\x9F\x98";
    NX_CHECK(text::utf8_safe_prefix(filled_four, filled_four.size()) == 1U);
    // A complete two-byte tail is kept when the buffer is exactly filled.
    NX_CHECK(text::utf8_safe_prefix(two_byte, two_byte.size()) == two_byte.size());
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
    run_suite("fixed_text_utf8_safe_prefix", test_utf8_safe_prefix);
}
