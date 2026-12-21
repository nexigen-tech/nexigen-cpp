// Light-header scenario tests for the JSON-free vocabulary (change
// slim-result-header, spec core/json-free-vocabulary).
//
// This TU includes only error_code.hpp and enum_engine.hpp: no umbrella
// result.hpp and no nlohmann header. The umbrella JSON/formatter assertions
// live in json_free_vocabulary_test.cpp.
#include <bit>
#include <array>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <string_view>
#include <type_traits>

#include <nexigen/core/enum_engine.hpp>
#include <nexigen/core/error_code.hpp>

namespace verify_enum {
enum class Color : std::uint8_t { Red, Green };
} // namespace verify_enum

namespace nexigen::core {
template <> struct EnumTraits<verify_enum::Color> {
    struct Entry {
        verify_enum::Color value;
        std::string_view name;
    };
    static constexpr std::array<Entry, 2> entries{{
        {verify_enum::Color::Red, "Red"},
        {verify_enum::Color::Green, "Green"},
    }};
};
} // namespace nexigen::core

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__);   \
        }                                                                                          \
    } while (false)

using nexigen::core::ErrorCode;
using nexigen::core::Result;
using nexigen::core::Status;

constexpr std::array<ErrorCode, 13> k_all_codes{{
    ErrorCode::Ok,
    ErrorCode::BufferFull,
    ErrorCode::BufferEmpty,
    ErrorCode::InvalidArgument,
    ErrorCode::SystemError,
    ErrorCode::NotInitialized,
    ErrorCode::RateLimited,
    ErrorCode::Conflict,
    ErrorCode::ResourceExhausted,
    ErrorCode::SecurityError,
    ErrorCode::UnsupportedFormat,
    ErrorCode::NotFound,
    ErrorCode::CorruptData,
}};

static_assert(std::is_same_v<Result<int>, std::expected<int, ErrorCode>>);
static_assert(std::is_same_v<Status, std::expected<void, ErrorCode>>);
static_assert(nexigen::core::to_string(ErrorCode::BufferFull) == "BufferFull");
static_assert(nexigen::core::enum_name(verify_enum::Color::Green) == "Green");

void test_names_round_trip() {
    for (const ErrorCode code : k_all_codes) {
        const std::string_view name = nexigen::core::to_string(code);
        NX_CHECK(!name.empty());
        ErrorCode parsed = ErrorCode::Ok;
        NX_CHECK(nexigen::core::from_string(name, parsed));
        NX_CHECK(parsed == code);
    }
    ErrorCode untouched = ErrorCode::Conflict;
    NX_CHECK(!nexigen::core::from_string("NotAnErrorCode", untouched));
    NX_CHECK(untouched == ErrorCode::Conflict);
    NX_CHECK(nexigen::core::to_string(std::bit_cast<ErrorCode>(
                 static_cast<std::underlying_type_t<ErrorCode>>(200))) == "Unknown");
}

void test_enum_engine() {
    NX_CHECK(nexigen::core::enum_name(verify_enum::Color::Red) == "Red");
    verify_enum::Color color = verify_enum::Color::Red;
    NX_CHECK(nexigen::core::enum_value("Green", color));
    NX_CHECK(color == verify_enum::Color::Green);
    NX_CHECK(!nexigen::core::enum_value("Blue", color));
    NX_CHECK(color == verify_enum::Color::Green);
}

} // namespace

int main() {
    test_names_round_trip();
    test_enum_engine();
    if (g_failures != 0) {
        std::fprintf(stderr, "json-free light vocabulary: %d/%d checks failed\n", g_failures,
                     g_checks);
        return 1;
    }
    std::printf("json-free light vocabulary: %d checks passed\n", g_checks);
    return 0;
}
