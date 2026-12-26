// nexigen::tools::contracts — build-tree-only JSON Schema subset validator.
//
// Test/tooling support only (ADR 0109): production modules never include or
// link this header. The generated descriptor tables carry the registered
// schema subset; this validator implements the same deterministic first-failure
// semantics as cmake/json_schema_engine.py (path + keyword parity fixtures).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::tools::contracts {

/// @brief Sentinel for absent descriptor indexes.
inline constexpr std::uint32_t kNoIndex = 0xFFFFFFFFu;

/// @brief Node flag bits shared with the generator.
inline constexpr std::uint32_t kFlagHasConst = 1U << 0U;
inline constexpr std::uint32_t kFlagHasEnum = 1U << 1U;
inline constexpr std::uint32_t kFlagHasMinimum = 1U << 2U;
inline constexpr std::uint32_t kFlagHasMaximum = 1U << 3U;
inline constexpr std::uint32_t kFlagHasMinLength = 1U << 4U;
inline constexpr std::uint32_t kFlagHasMaxLength = 1U << 5U;
inline constexpr std::uint32_t kFlagHasPattern = 1U << 6U;
inline constexpr std::uint32_t kFlagHasMinItems = 1U << 7U;
inline constexpr std::uint32_t kFlagHasMaxItems = 1U << 8U;
inline constexpr std::uint32_t kFlagHasRef = 1U << 9U;
inline constexpr std::uint32_t kFlagHasItems = 1U << 10U;

/// @brief Match-type bits shared with the generator.
inline constexpr std::uint32_t kTypeObject = 1U << 0U;
inline constexpr std::uint32_t kTypeArray = 1U << 1U;
inline constexpr std::uint32_t kTypeString = 1U << 2U;
inline constexpr std::uint32_t kTypeInteger = 1U << 3U;
inline constexpr std::uint32_t kTypeNumber = 1U << 4U;
inline constexpr std::uint32_t kTypeBoolean = 1U << 5U;
inline constexpr std::uint32_t kTypeNull = 1U << 6U;

/// @brief Scalar JSON literal kind for `const` / `enum` descriptor rows.
enum class LiteralKind : std::uint32_t {
    null_value = 0,
    boolean = 1,
    integer = 2,
    number = 3,
    string = 4,
};

/// @brief One scalar literal descriptor.
struct LiteralDescriptor {
    LiteralKind kind{LiteralKind::null_value};
    bool bool_value{false};
    std::int64_t int_value{0};
    double number_value{0.0};
    std::uint32_t string_index{kNoIndex};
};

/// @brief One object property descriptor: name string index and child node.
struct PropertyDescriptor {
    std::uint32_t name{kNoIndex};
    std::uint32_t node{kNoIndex};
};

/// @brief Normalized schema node descriptor.
struct NodeDescriptor {
    std::uint32_t type_mask{0};
    std::uint32_t flags{0};
    std::uint32_t ref_node{kNoIndex};
    std::uint32_t const_literal{kNoIndex};
    std::uint32_t enum_offset{0};
    std::uint32_t enum_count{0};
    std::uint32_t property_offset{0};
    std::uint32_t property_count{0};
    std::uint32_t required_offset{0};
    std::uint32_t required_count{0};
    std::uint32_t additional_mode{0}; ///< 0 allow, 1 deny, 2 schema node.
    std::uint32_t additional_node{kNoIndex};
    std::uint32_t items_node{kNoIndex};
    std::uint32_t prefix_offset{0};
    std::uint32_t prefix_count{0};
    std::uint32_t oneof_offset{0};
    std::uint32_t oneof_count{0};
    std::uint32_t anyof_offset{0};
    std::uint32_t anyof_count{0};
    std::uint32_t allof_offset{0};
    std::uint32_t allof_count{0};
    std::uint32_t pattern_string{kNoIndex};
    double minimum{0.0};
    double maximum{0.0};
    std::uint32_t min_length{0};
    std::uint32_t max_length{0};
    std::uint32_t min_items{0};
    std::uint32_t max_items{0};
};

/// @brief Complete descriptor for one registered schema id/version.
struct SchemaDescriptor {
    std::string_view id{};
    std::uint32_t version{0};
    std::string_view kind{};
    const NodeDescriptor* nodes{nullptr};
    std::size_t node_count{0};
    const PropertyDescriptor* properties{nullptr};
    std::size_t property_count{0};
    const LiteralDescriptor* literals{nullptr};
    std::size_t literal_count{0};
    const std::uint32_t* node_lists{nullptr};
    std::size_t node_list_count{0};
    const std::uint32_t* required_names{nullptr};
    std::size_t required_name_count{0};
    const std::uint32_t* enum_literals{nullptr};
    std::size_t enum_literal_count{0};
    const std::string_view* strings{nullptr};
    std::size_t string_count{0};
    std::uint32_t root_node{0};
};

/// @brief Deterministic validation result (first failure path and keyword).
struct ValidationResult {
    bool ok{true};
    std::string path{};    ///< JSON path, `$` at root; empty when ok.
    std::string keyword{}; ///< Failing keyword; empty when ok.
    std::string message{}; ///< Human-readable detail; empty when ok.
};

/// @brief Find a generated schema descriptor by id (nullptr when unknown).
[[nodiscard]] const SchemaDescriptor* find_schema(std::string_view id) noexcept;

/// @brief Validate an instance against the generated descriptor for `schema_id`.
[[nodiscard]] ValidationResult validate_json(std::string_view schema_id,
                                             const nlohmann::json& instance);

/// @brief Validate an instance against a specific generated descriptor.
[[nodiscard]] ValidationResult validate_document(const SchemaDescriptor& schema,
                                                 const nlohmann::json& instance);

/// @brief Render a conformance failure naming schema, source emitter and path.
[[nodiscard]] std::string format_failure(std::string_view schema_id, std::string_view source,
                                         const ValidationResult& result);

} // namespace nexigen::tools::contracts
