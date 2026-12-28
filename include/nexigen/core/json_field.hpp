// nexigen::core — cold-path JSON field-extraction vocabulary (change
// refactor-complexity-hotspots; spec core/serialization).
//
// Every manifest/config from_json probes nlohmann::json objects the same way:
// find the key, check the type, assign the value, otherwise leave the
// destination untouched. This header carries that probe exactly once so the
// deserializers stay flat and readable.
//
// Constraints (core/serialization): these helpers are noexcept, never throw,
// abort or terminate under JSON_NOEXCEPTION=1, and are cold-path only — they
// allocate std::string/nodes and must never be reached from a producer or
// worker hot path. No hot-path header may include this file.
//
// The bool result reports whether the field was present and accepted; per-field
// readers are tolerant by design, so callers usually ignore it, while the
// collect_* helpers use it to reject a whole document.
#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace nexigen::core::json_field {

/// @brief Read a string field, assigning only on success.
///
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, left untouched unless the field exists and is a
///        string.
/// @return `true` when the key exists, holds a string, and `out` was assigned;
///         `false` otherwise.
/// @note Spec `core/serialization`, requirement "Manifest and config
///       deserialization uses a shared field vocabulary".
inline bool read_string(const nlohmann::json& object, const char* key, std::string& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) {
        return false;
    }
    out = it->get<std::string>();
    return true;
}

/// @brief Read an optional string field, distinguishing absence from a type error.
///
/// Unlike `read_string`, this helper accepts a missing key but rejects a key
/// whose value is not a string. Deserializers that must leave the whole target
/// unchanged on a mistyped field use it to decide whether the document is
/// acceptable.
///
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, assigned only when the key exists and is a string.
/// @return `false` only when the key exists and is not a string; `true` for an
///         absent key or a successful assignment.
/// @note Spec `core/serialization`, requirement "Manifest and config
///       deserialization uses a shared field vocabulary".
inline bool read_string_optional(const nlohmann::json& object, const char* key,
                                 std::string& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    out = it->get<std::string>();
    return true;
}

/// @brief Read a boolean field, assigning only on success.
///
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, left untouched unless the field exists and is a
///        boolean.
/// @return `true` when the key exists, holds a boolean, and `out` was assigned;
///         `false` otherwise.
/// @note Spec `core/serialization`, requirement "Manifest and config
///       deserialization uses a shared field vocabulary".
inline bool read_bool(const nlohmann::json& object, const char* key, bool& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_boolean()) {
        return false;
    }
    out = it->get<bool>();
    return true;
}

/// @brief Convert a bare JSON number to a signed destination bounded by `T`.
///
/// Unsigned JSON values are accepted only when they fit in `std::int64_t`;
/// negative and out-of-range values are rejected without aborting.
///
/// @tparam T Signed destination type (constrained by
///         `std::is_signed_v<T>`).
/// @param value JSON value to convert.
/// @param out Destination, assigned only when the value is in range.
/// @return `true` when `value` is a number representable in `T` and `out` was
///         assigned; `false` otherwise.
/// @note Spec `core/serialization`, requirement "Field-extraction helpers are
///       non-throwing and cold-path only".
template <class T> bool to_signed(const nlohmann::json& value, T& out) noexcept {
    static_assert(std::is_signed_v<T>, "to_signed requires a signed destination");
    std::int64_t wide = 0;
    if (value.is_number_unsigned()) {
        const std::uint64_t raw = value.get<std::uint64_t>();
        if (raw > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return false;
        }
        wide = static_cast<std::int64_t>(raw);
    } else if (value.is_number_integer()) {
        wide = value.get<std::int64_t>();
    } else {
        return false;
    }
    if (wide < static_cast<std::int64_t>(std::numeric_limits<T>::min()) ||
        wide > static_cast<std::int64_t>(std::numeric_limits<T>::max())) {
        return false;
    }
    out = static_cast<T>(wide);
    return true;
}

/// @brief Read a signed field bounded by the destination type.
///
/// @tparam T Signed destination type (constrained by
///         `std::is_signed_v<T>`).
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, left untouched unless the field is a number in
///        range.
/// @return `true` when the key exists, holds an in-range number, and `out` was
///         assigned; `false` otherwise.
/// @note Spec `core/serialization`, requirement "Manifest and config
///       deserialization uses a shared field vocabulary".
template <class T>
bool read_signed(const nlohmann::json& object, const char* key, T& out) noexcept {
    const auto it = object.find(key);
    return it != object.end() && to_signed(*it, out);
}

/// @brief Read a nullable signed field bounded by the destination type.
///
/// A JSON `null` clears `out` to `std::nullopt`; a wrong-typed or out-of-range
/// value leaves `out` untouched and returns `false`.
///
/// @tparam T Signed destination type (constrained by
///         `std::is_signed_v<T>`).
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination `std::optional`, set to `std::nullopt` on a JSON
///        `null` and to the value on an in-range number.
/// @return `true` when the key exists and is a `null` or an in-range integer;
///         `false` otherwise (including a missing key).
/// @note Spec `core/serialization`, requirement "Field-extraction helpers are
///       non-throwing and cold-path only".
template <class T>
bool read_nullable_signed(const nlohmann::json& object, const char* key,
                          std::optional<T>& out) noexcept {
    static_assert(std::is_signed_v<T>, "read_nullable_signed requires a signed destination");
    const auto it = object.find(key);
    if (it == object.end()) {
        return false;
    }
    if (it->is_null()) {
        out = std::nullopt;
        return true;
    }
    T value{};
    if (!to_signed(*it, value)) {
        return false;
    }
    out = value;
    return true;
}

/// @brief Read an optional string field: absent is valid, wrong type rejects.
///
/// The `true` result for a missing key distinguishes this from `read_string`,
/// which reports a missing key as `false`. It is the canonical form of the
/// all-or-nothing validation pattern where an absent field keeps its default
/// but a wrong-typed field rejects the whole document.
///
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is a string.
/// @return `true` when the key is absent or holds a string; `false` when the
///         key holds a non-string.
inline bool read_optional_string(const nlohmann::json& object, const char* key,
                                 std::string& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    out = it->get<std::string>();
    return true;
}

/// @brief Read an optional boolean field: absent is valid, wrong type rejects.
///
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is a boolean.
/// @return `true` when the key is absent or holds a boolean; `false` when the
///         key holds a non-boolean.
inline bool read_optional_bool(const nlohmann::json& object, const char* key, bool& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end()) {
        return true;
    }
    if (!it->is_boolean()) {
        return false;
    }
    out = it->get<bool>();
    return true;
}

/// @brief Convert a bare JSON number to an unsigned destination bounded by `T`.
///
/// A negative, non-integer, or out-of-range value is rejected; nothing aborts.
///
/// @tparam T Unsigned destination type (constrained by
///         `std::is_unsigned_v<T>`).
/// @param value JSON value to convert.
/// @param out Destination, assigned only when the value is in range.
/// @return `true` when `value` is a non-negative integer representable in `T`
///         and `out` was assigned; `false` otherwise.
/// @note Spec `core/serialization`, requirement "Field-extraction helpers are
///       non-throwing and cold-path only".
template <class T> bool to_unsigned(const nlohmann::json& value, T& out) noexcept {
    static_assert(std::is_unsigned_v<T>, "to_unsigned requires an unsigned destination");
    if (!value.is_number_unsigned()) {
        return false;
    }
    const std::uint64_t raw = value.get<std::uint64_t>();
    if (raw > static_cast<std::uint64_t>(std::numeric_limits<T>::max())) {
        return false;
    }
    out = static_cast<T>(raw);
    return true;
}

/// @brief Read an optional unsigned field: absent is valid, wrong type rejects.
///
/// @tparam T Unsigned destination type (constrained by `std::is_unsigned_v<T>`).
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is an in-range unsigned.
/// @return `true` when the key is absent or holds an in-range value; `false`
///         when the key holds a non-unsigned or out-of-range value.
template <class T>
bool read_optional_unsigned(const nlohmann::json& object, const char* key, T& out) noexcept {
    static_assert(std::is_unsigned_v<T>, "read_optional_unsigned requires an unsigned destination");
    const auto it = object.find(key);
    if (it == object.end()) {
        return true;
    }
    return to_unsigned(*it, out);
}

/// @brief Validate an optional field through a callable: absent is valid.
///
/// When the key is absent, returns `true` and does not invoke `fn`. Otherwise
/// forwards the JSON value to `fn`, which returns whether the value is valid.
/// This is the canonical form for an optional nested object validated by an
/// existing parser (for example a ThreadSpec parsed by
/// `nexigen::runtime::parse_thread_spec_json`).
///
/// @tparam Fn Callable invocable as `fn(const nlohmann::json&) -> bool`.
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param fn Validator invoked only when the key is present.
/// @return `true` when the key is absent or `fn` accepts the value; `false`
///         when `fn` rejects it.
template <class Fn>
bool read_optional_object(const nlohmann::json& object, const char* key, Fn&& fn) noexcept {
    const auto it = object.find(key);
    if (it == object.end()) {
        return true;
    }
    return std::forward<Fn>(fn)(*it);
}

/// @brief Read an unsigned field bounded by the destination type.
///
/// A value above `std::numeric_limits<T>::max()` is rejected: the destination
/// is left untouched and nothing aborts.
///
/// @tparam T Unsigned destination type (constrained by
///         `std::is_unsigned_v<T>`).
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, left untouched unless the field is a non-negative
///        integer in range.
/// @return `true` when the key exists, holds an in-range value, and `out` was
///         assigned; `false` otherwise.
/// @note Spec `core/serialization`, requirement "Manifest and config
///       deserialization uses a shared field vocabulary".
template <class T>
bool read_unsigned(const nlohmann::json& object, const char* key, T& out) noexcept {
    const auto it = object.find(key);
    return it != object.end() && to_unsigned(*it, out);
}

/// @brief Read any JSON number into a double target.
///
/// A missing or non-numeric field leaves `out` untouched.
///
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is a JSON number.
/// @return `true` when the key exists and holds a number; `false` otherwise.
inline bool read_number(const nlohmann::json& object, const char* key, double& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number()) {
        return false;
    }
    out = it->get<double>();
    return true;
}

/// @brief Read a counter value into an unsigned 64-bit target.
///
/// Accepts either a JSON unsigned number or a positive signed integer (for
/// compatibility with counters historically serialized as signed); a negative
/// or non-integer value leaves `out` untouched.
///
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination, assigned only when the field is a non-negative
///        integer.
/// @return `true` when the key holds a non-negative integer; `false` otherwise.
inline bool read_counter(const nlohmann::json& object, const char* key,
                         std::uint64_t& out) noexcept {
    const auto it = object.find(key);
    if (it == object.end()) {
        return false;
    }
    if (it->is_number_unsigned()) {
        out = it->get<std::uint64_t>();
        return true;
    }
    if (it->is_number_integer()) {
        const std::int64_t value = it->get<std::int64_t>();
        if (value > 0) {
            out = static_cast<std::uint64_t>(value);
            return true;
        }
    }
    return false;
}

/// @brief Read a nested object and hand it to a callable.
///
/// @tparam Fn Callable invocable as `fn(const nlohmann::json&)`; not required
///         to be `noexcept`, but the helper itself is.
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param fn Callable invoked with the nested object when the field is present
///        and an object.
/// @return `true` when the key exists, holds an object, and `fn` was invoked;
///         `false` otherwise (the destination stays untouched).
/// @note Spec `core/serialization`, scenario "Object and array composition
///       keep the current semantics".
template <class Fn>
bool read_object(const nlohmann::json& object, const char* key, Fn&& fn) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_object()) {
        return false;
    }
    std::forward<Fn>(fn)(*it);
    return true;
}

/// @brief Walk a present array in document order.
///
/// An absent key or a non-array value is ignored and reported as success,
/// which is how the manifests treat an optional collection.
///
/// @tparam Fn Callable invocable as `fn(const nlohmann::json&) -> bool`.
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param fn Visitor for each element; returning `false` rejects the whole
///        document.
/// @return `false` when `fn` rejected an element; `true` otherwise, including
///         for an absent or non-array field.
/// @note Spec `core/serialization`, scenario "Object and array composition
///       keep the current semantics".
template <class Fn>
bool collect_array(const nlohmann::json& object, const char* key, Fn&& fn) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_array()) {
        return true;
    }
    auto&& callable = fn;
    for (const nlohmann::json& element : *it) {
        if (!callable(element)) {
            return false;
        }
    }
    return true;
}

/// @brief Collect a present array of values into `out`.
///
/// An absent key or a non-array value leaves `out` unchanged and succeeds; a
/// rejected element also leaves `out` unchanged.
///
/// @tparam T Element type collected into the vector.
/// @tparam Convert Callable invocable as
///         `convert(const nlohmann::json&, T&) -> bool`; returning `false`
///         rejects the collection.
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination vector, replaced only on full success.
/// @param convert Per-element converter filling one `T`.
/// @return `true` on success (including an absent or non-array field);
///         `false` when any element was rejected.
/// @note Spec `core/serialization`, scenario "Object and array composition
///       keep the current semantics".
template <class T, class Convert>
bool collect_array_into(const nlohmann::json& object, const char* key, std::vector<T>& out,
                        Convert&& convert) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_array()) {
        return true;
    }
    auto&& convert_element = convert;
    std::vector<T> parsed;
    parsed.reserve(it->size());
    for (const nlohmann::json& element : *it) {
        T value{};
        if (!convert_element(element, value)) {
            return false;
        }
        parsed.push_back(std::move(value));
    }
    out = std::move(parsed);
    return true;
}

/// @brief Collect a present array of objects into `out`.
///
/// A non-object element rejects the whole collection (returns `false` and
/// leaves `out` unchanged); an absent key or a non-array value leaves `out`
/// unchanged and succeeds.
///
/// @tparam T Element type collected into the vector.
/// @tparam Parse Callable invocable as `parse(const nlohmann::json&, T&)`,
///         filling one element from an object.
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param out Destination vector, replaced only when every element parses.
/// @param parse Per-element parser.
/// @return `true` on success (including an absent or non-array field);
///         `false` when a non-object element was found.
/// @note Spec `core/serialization`, scenario "Object and array composition
///       keep the current semantics".
template <class T, class Parse>
bool collect_object_array(const nlohmann::json& object, const char* key, std::vector<T>& out,
                          Parse&& parse) noexcept {
    auto&& fill = parse;
    return collect_array_into<T>(object, key, out,
                                 [&fill](const nlohmann::json& element, T& value) noexcept {
                                     if (!element.is_object()) {
                                         return false;
                                     }
                                     fill(element, value);
                                     return true;
                                 });
}

/// @brief Copy a string field into a fixed-size char buffer.
///
/// Truncates at `capacity` and zero-fills the remainder; an empty JSON string
/// clears the buffer.
///
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param destination Caller-owned buffer of at least `capacity` bytes.
/// @param capacity Number of bytes writable in `destination`.
/// @return `true` when the key exists, holds a string, and the buffer was
///         written; `false` for a missing/wrong-typed field or a null buffer.
/// @note Spec `core/serialization`, requirement "Manifest and config
///       deserialization uses a shared field vocabulary".
inline bool read_fixed_string(const nlohmann::json& object, const char* key, char* destination,
                              std::size_t capacity) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string() || destination == nullptr) {
        return false;
    }
    const std::string value = it->get<std::string>();
    const std::size_t take = value.size() < capacity ? value.size() : capacity;
    for (std::size_t i = 0; i < take; ++i) {
        destination[i] = value[i];
    }
    for (std::size_t i = take; i < capacity; ++i) {
        destination[i] = '\0';
    }
    return true;
}

/// @brief Copy a string field into a fixed-size byte buffer.
///
/// Truncates at `capacity` and zero-fills the remainder.
///
/// @param object JSON object to probe.
/// @param key Field name to look up.
/// @param destination Caller-owned buffer of at least `capacity` bytes.
/// @param capacity Number of bytes writable in `destination`.
/// @return `true` when the key exists, holds a string, and the buffer was
///         written; `false` for a missing/wrong-typed field or a null buffer.
/// @note Spec `core/serialization`, requirement "Manifest and config
///       deserialization uses a shared field vocabulary".
inline bool read_fixed_bytes(const nlohmann::json& object, const char* key,
                             std::uint8_t* destination, std::size_t capacity) noexcept {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string() || destination == nullptr) {
        return false;
    }
    const std::string value = it->get<std::string>();
    const std::size_t take = value.size() < capacity ? value.size() : capacity;
    for (std::size_t i = 0; i < take; ++i) {
        destination[i] = static_cast<std::uint8_t>(value[i]);
    }
    for (std::size_t i = take; i < capacity; ++i) {
        destination[i] = 0U;
    }
    return true;
}

/// @brief Shared private JSON-schema validation runtime vocabulary.
///
/// Owner-generated production headers retain their schema/profile descriptor
/// tables and thin wrappers, while the validation engine lives once in
/// `src/core/json_field.cpp` (ADR 0123). All types and functions are cold-path
/// only, non-throwing and bounded; no hot-path header may include this file.
} // namespace nexigen::core::json_field

namespace nexigen::core::json_schema {

/// @brief Sentinel index used by descriptor tables for absent entries.
inline constexpr std::uint32_t kNoIndex = 0xFFFFFFFFu;
/// @brief Node has a `const` literal descriptor.
inline constexpr std::uint32_t kFlagHasConst = 1U << 0U;
/// @brief Node has an `enum` literal list.
inline constexpr std::uint32_t kFlagHasEnum = 1U << 1U;
/// @brief Node declares `minimum`.
inline constexpr std::uint32_t kFlagHasMinimum = 1U << 2U;
/// @brief Node declares `maximum`.
inline constexpr std::uint32_t kFlagHasMaximum = 1U << 3U;
/// @brief Node declares `minLength`.
inline constexpr std::uint32_t kFlagHasMinLength = 1U << 4U;
/// @brief Node declares `maxLength`.
inline constexpr std::uint32_t kFlagHasMaxLength = 1U << 5U;
/// @brief Node declares `pattern`.
inline constexpr std::uint32_t kFlagHasPattern = 1U << 6U;
/// @brief Node declares `minItems`.
inline constexpr std::uint32_t kFlagHasMinItems = 1U << 7U;
/// @brief Node declares `maxItems`.
inline constexpr std::uint32_t kFlagHasMaxItems = 1U << 8U;
/// @brief Node declares a local `$ref` target.
inline constexpr std::uint32_t kFlagHasRef = 1U << 9U;
/// @brief Node declares `items`.
inline constexpr std::uint32_t kFlagHasItems = 1U << 10U;
/// @brief Instance type bit for JSON objects.
inline constexpr std::uint32_t kTypeObject = 1U << 0U;
/// @brief Instance type bit for JSON arrays.
inline constexpr std::uint32_t kTypeArray = 1U << 1U;
/// @brief Instance type bit for JSON strings.
inline constexpr std::uint32_t kTypeString = 1U << 2U;
/// @brief Instance type bit for JSON integers.
inline constexpr std::uint32_t kTypeInteger = 1U << 3U;
/// @brief Instance type bit for JSON numbers.
inline constexpr std::uint32_t kTypeNumber = 1U << 4U;
/// @brief Instance type bit for JSON booleans.
inline constexpr std::uint32_t kTypeBoolean = 1U << 5U;
/// @brief Instance type bit for JSON null.
inline constexpr std::uint32_t kTypeNull = 1U << 6U;
/// @brief Maximum recursion depth for local `$ref` and nested validation.
inline constexpr std::uint32_t kMaxRefDepth = 512U;

/// @brief Discriminator for `const`/`enum` literal descriptors.
enum class LiteralKind : std::uint32_t {
    null_value = 0, ///< JSON null.
    boolean = 1,    ///< JSON boolean.
    integer = 2,    ///< JSON integer literal.
    number = 3,     ///< JSON floating-point literal.
    string = 4,     ///< JSON string literal.
};

/// @brief One `const`/`enum` literal stored by a generated descriptor table.
struct LiteralDescriptor {
    LiteralKind kind{LiteralKind::null_value}; ///< Literal value kind.
    bool bool_value{false};                    ///< Boolean payload.
    std::int64_t int_value{0};                 ///< Integer payload.
    double number_value{0.0};                  ///< Number payload.
    std::uint32_t string_index{kNoIndex};      ///< Index into schema strings.
};

/// @brief One declared object property: name string index and child node.
struct PropertyDescriptor {
    std::uint32_t name{kNoIndex}; ///< Index into schema strings.
    std::uint32_t node{kNoIndex}; ///< Child schema node index.
};

/// @brief Flat compiled node descriptor generated from a schema node.
struct NodeDescriptor {
    std::uint32_t type_mask{0};              ///< Accepted instance type bits.
    std::uint32_t flags{0};                  ///< `kFlagHas*` presence bits.
    std::uint32_t ref_node{kNoIndex};        ///< Local `$ref` target node.
    std::uint32_t const_literal{kNoIndex};   ///< `const` literal index.
    std::uint32_t enum_offset{0};            ///< Enum literal list offset.
    std::uint32_t enum_count{0};             ///< Enum literal count.
    std::uint32_t property_offset{0};        ///< Property descriptor offset.
    std::uint32_t property_count{0};         ///< Property descriptor count.
    std::uint32_t required_offset{0};        ///< Required name offset.
    std::uint32_t required_count{0};         ///< Required name count.
    std::uint32_t additional_mode{0};        ///< 0 allow, 1 reject, 2 schema.
    std::uint32_t additional_node{kNoIndex}; ///< Additional-properties node.
    std::uint32_t items_node{kNoIndex};      ///< Array `items` node.
    std::uint32_t prefix_offset{0};          ///< `prefixItems` node offset.
    std::uint32_t prefix_count{0};           ///< `prefixItems` node count.
    std::uint32_t oneof_offset{0};           ///< `oneOf` node offset.
    std::uint32_t oneof_count{0};            ///< `oneOf` node count.
    std::uint32_t anyof_offset{0};           ///< `anyOf` node offset.
    std::uint32_t anyof_count{0};            ///< `anyOf` node count.
    std::uint32_t allof_offset{0};           ///< `allOf` node offset.
    std::uint32_t allof_count{0};            ///< `allOf` node count.
    std::uint32_t pattern_string{kNoIndex};  ///< `pattern` string index.
    double minimum{0.0};                     ///< Lower numeric bound.
    double maximum{0.0};                     ///< Upper numeric bound.
    std::uint32_t min_length{0};             ///< Minimum string length.
    std::uint32_t max_length{0};             ///< Maximum string length.
    std::uint32_t min_items{0};              ///< Minimum array items.
    std::uint32_t max_items{0};              ///< Maximum array items.
};

/// @brief Root descriptor linking a schema's constexpr descriptor tables.
struct SchemaDescriptor {
    const NodeDescriptor* nodes{nullptr};          ///< Node table.
    std::size_t node_count{0};                     ///< Node table size.
    const PropertyDescriptor* properties{nullptr}; ///< Property table.
    std::size_t property_count{0};                 ///< Property table size.
    const LiteralDescriptor* literals{nullptr};    ///< Literal table.
    std::size_t literal_count{0};                  ///< Literal table size.
    const std::uint32_t* node_lists{nullptr};      ///< Node-list table.
    std::size_t node_list_count{0};                ///< Node-list table size.
    const std::uint32_t* required_names{nullptr};  ///< Required names table.
    std::size_t required_name_count{0};            ///< Required names size.
    const std::uint32_t* enum_literals{nullptr};   ///< Enum list table.
    std::size_t enum_literal_count{0};             ///< Enum list size.
    const std::string_view* strings{nullptr};      ///< String table.
    std::size_t string_count{0};                   ///< String table size.
    std::uint32_t root_node{0};                    ///< Root node index.
};

/// @brief Bounded first-failure description (path and schema keyword).
struct ValidationFailure {
    char path[256]{};   ///< First failing instance path.
    char keyword[64]{}; ///< Failing schema keyword.
};

/// @brief Validate an instance against a compiled schema descriptor.
///
/// @param schema Descriptor tables for the schema or profile variant.
/// @param instance Parsed JSON document to validate.
/// @param failure Receives bounded path/keyword on the first failure.
/// @param relax_required When `true`, omit `required` checks (partial profile).
/// @return `true` when the instance satisfies the descriptor; `false` otherwise.
[[nodiscard]] bool validate_descriptor(const SchemaDescriptor& schema,
                                       const nlohmann::json& instance, ValidationFailure& failure,
                                       bool relax_required) noexcept;

/// @brief Lowercase string values at a declared schema path.
///
/// @param node JSON root or value to normalize in place.
/// @param path Dotted path; `[]` marks array traversal and an empty tail targets
///        the current value.
void normalize_lowercase_path(nlohmann::json& node, std::string_view path) noexcept;

} // namespace nexigen::core::json_schema
