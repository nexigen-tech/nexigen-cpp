// Umbrella scenario tests for the JSON-free vocabulary (change
// slim-result-header, spec core/json-free-vocabulary).
//
// The light-header names/aliases are tested in json_free_light_test.cpp. This
// TU includes the umbrella result.hpp and pins the pre-change JSON, formatter
// and enum-glue output. The glue lives in enum_traits.hpp and is no longer
// pulled in by the umbrella (change json-out-of-line-core), so the TU includes
// it explicitly.
#include <array>
#include <cstdio>
#include <format>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/core/result.hpp>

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
using nexigen::core::LogLevel;

constexpr std::array<LogLevel, 7> k_all_levels{{
    LogLevel::Verbose,
    LogLevel::Debug,
    LogLevel::Info,
    LogLevel::Warning,
    LogLevel::Error,
    LogLevel::Fatal,
    LogLevel::Off,
}};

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

void test_umbrella_json_and_formatter() {
    NX_CHECK(std::format("{}", ErrorCode::BufferFull) == "BufferFull");
    // @scenario core/json-declarations#The definitions are in the library
    for (const ErrorCode code : k_all_codes) {
        const nlohmann::json encoded = code;
        NX_CHECK(encoded.is_string());
        NX_CHECK(encoded.get<std::string>() == nexigen::core::to_string(code));
        ErrorCode parsed = ErrorCode::Ok;
        const nlohmann::json document = encoded;
        from_json(document, parsed);
        NX_CHECK(parsed == code);
    }
    // @scenario core/json-declarations#Round trip holds
    for (const LogLevel level : k_all_levels) {
        const nlohmann::json encoded = level;
        NX_CHECK(encoded.is_string());
        NX_CHECK(encoded.get<std::string>() == nexigen::core::to_string(level));
        LogLevel parsed = LogLevel::Off;
        const nlohmann::json document = encoded;
        from_json(document, parsed);
        NX_CHECK(parsed == level);
    }
}

void test_enum_glue() {
    nlohmann::json encoded;
    nexigen::core::mandate::enum_to_json(encoded, ErrorCode::RateLimited);
    NX_CHECK(encoded == "RateLimited");

    ErrorCode parsed = ErrorCode::Ok;
    nexigen::core::mandate::enum_from_json(nlohmann::json("Conflict"), parsed);
    NX_CHECK(parsed == ErrorCode::Conflict);

    // A non-string and an unknown name leave the target untouched.
    parsed = ErrorCode::Ok;
    nexigen::core::mandate::enum_from_json(nlohmann::json(7), parsed);
    NX_CHECK(parsed == ErrorCode::Ok);
    nexigen::core::mandate::enum_from_json(nlohmann::json("Bogus"), parsed);
    NX_CHECK(parsed == ErrorCode::Ok);

    const nlohmann::json document = {{"code", "SystemError"}};
    ErrorCode target = ErrorCode::Ok;
    nexigen::core::mandate::read_enum(document, "code", target);
    NX_CHECK(target == ErrorCode::SystemError);

    target = ErrorCode::Ok;
    nexigen::core::mandate::read_enum(nlohmann::json{{"code", 7}}, "code", target);
    NX_CHECK(target == ErrorCode::Ok);

    // read_optional_enum: absent key is valid, wrong type/name is rejected.
    NX_CHECK(nexigen::core::mandate::read_optional_enum(document, "missing", target));
    NX_CHECK(nexigen::core::mandate::read_optional_enum(document, "code", target));
    NX_CHECK(target == ErrorCode::SystemError);
    NX_CHECK(
        !nexigen::core::mandate::read_optional_enum(nlohmann::json{{"code", 7}}, "code", target));
    NX_CHECK(!nexigen::core::mandate::read_optional_enum(nlohmann::json{{"code", "Bogus"}}, "code",
                                                         target));

    // @scenario core/json-declarations#Invalid input does not terminate
    for (const nlohmann::json& hostile :
         {nlohmann::json(7), nlohmann::json("Bogus"), nlohmann::json()}) {
        ErrorCode code = ErrorCode::Conflict;
        from_json(hostile, code);
        NX_CHECK(code == ErrorCode::Conflict);
        LogLevel level = LogLevel::Info;
        from_json(hostile, level);
        NX_CHECK(level == LogLevel::Info);
    }
}

} // namespace

int main() {
    test_umbrella_json_and_formatter();
    test_enum_glue();
    if (g_failures != 0) {
        std::fprintf(stderr, "json-free vocabulary: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("json-free vocabulary: %d checks passed\n", g_checks);
    return 0;
}
