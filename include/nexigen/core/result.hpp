// nexigen::core — exception-free error model (design.md D1).
//
// Result<T, E = ErrorCode> is std::expected<T, E>; Status is
// std::expected<void, ErrorCode>. Every fallible nexigen API returns one of
// these by value: no heap allocation, no locks, no exception paths.
//
// HARD USAGE RULE — never call value() (or unchecked error()) on a Result:
// under -fno-exceptions it degenerates to std::abort(), which looks like a
// crash in production. Branch on has_value() and read the payload via *res /
// res-> and the failure via res.error() only after the branch.
//
// This is the UMBRELLA header. The JSON-free vocabulary lives in
// `error_code.hpp`; a hot-path header should include that instead. This header
// also carries the serialization-mandate machinery and the ErrorCode JSON pair,
// so it keeps providing exactly what it provided before the split.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/core/error_code.hpp>
#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::core {

/// @brief ADL JSON writer: the value is exactly `to_string(code)`.
///
/// @param j JSON value overwritten with the name string.
/// @param code Error code to serialize.
/// @note Spec `core/result`, requirement "ErrorCode JSON serialization";
///       mandate 10. Cold path only.
inline void to_json(nlohmann::json& j, const ErrorCode code) {
    mandate::enum_to_json(j, code);
}

/// @brief ADL JSON reader, strictly non-throwing under `JSON_NOEXCEPTION=1`.
///
/// A non-string value (number, object, array, null) yields no pointer, and an
/// unknown name is rejected; in both cases `out` is unchanged (the caller
/// pre-sets its fallback).
///
/// @param j JSON value to read.
/// @param out Destination, untouched on a non-string value or unknown name.
/// @note Spec `core/result`, requirement "ErrorCode JSON serialization";
///       mandate 10. Never aborts regardless of input.
inline void from_json(const nlohmann::json& j, ErrorCode& out) noexcept {
    mandate::enum_from_json(j, out);
}

} // namespace nexigen::core
