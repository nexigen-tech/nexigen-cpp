// nexigen::tools::contracts — bounded subset validator over generated descriptors.
#include <nexigen/tools/contracts/json_schema_validator.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <regex>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/tools/contracts/generated_json_schema_descriptors.hpp>

namespace nexigen::tools::contracts {
namespace {

constexpr std::uint32_t kMaxRefDepth = 512U;

[[nodiscard]] ValidationResult failure(std::string_view path, std::string_view keyword,
                                       std::string message) {
    ValidationResult result{};
    result.ok = false;
    result.path = path.empty() ? "$" : std::string(path);
    result.keyword = std::string(keyword);
    result.message = std::move(message);
    return result;
}

[[nodiscard]] std::string child_path(std::string_view path, std::string_view key) {
    if (path.empty()) {
        return std::string(key);
    }
    return std::string(path) + "." + std::string(key);
}

[[nodiscard]] std::string index_path(std::string_view path, std::size_t index) {
    return std::string(path) + "[" + std::to_string(index) + "]";
}

[[nodiscard]] const NodeDescriptor& node_at(const SchemaDescriptor& schema, std::uint32_t index) {
    return schema.nodes[index];
}

[[nodiscard]] std::string_view string_at(const SchemaDescriptor& schema, std::uint32_t index) {
    return schema.strings[index];
}

[[nodiscard]] bool literal_equals(const SchemaDescriptor& schema, const LiteralDescriptor& literal,
                                  const nlohmann::json& instance) {
    switch (literal.kind) {
        case LiteralKind::null_value: return instance.is_null();
        case LiteralKind::boolean:
            return instance.is_boolean() && instance.get<bool>() == literal.bool_value;
        case LiteralKind::integer: {
            if (!instance.is_number()) {
                return false;
            }
            if (instance.is_number_unsigned()) {
                if (literal.int_value < 0) {
                    return false;
                }
                return instance.get<std::uint64_t>() ==
                       static_cast<std::uint64_t>(literal.int_value);
            }
            if (instance.is_number_integer()) {
                return instance.get<std::int64_t>() == literal.int_value;
            }
            return instance.get<double>() == static_cast<double>(literal.int_value);
        }
        case LiteralKind::number:
            return instance.is_number() && instance.get<double>() == literal.number_value;
        case LiteralKind::string:
            return instance.is_string() && instance.get_ref<const std::string&>() ==
                                               string_at(schema, literal.string_index);
    }
    return false;
}

[[nodiscard]] std::uint32_t instance_type_bits(const nlohmann::json& instance) {
    if (instance.is_object()) {
        return kTypeObject;
    }
    if (instance.is_array()) {
        return kTypeArray;
    }
    if (instance.is_string()) {
        return kTypeString;
    }
    if (instance.is_boolean()) {
        return kTypeBoolean;
    }
    if (instance.is_null()) {
        return kTypeNull;
    }
    if (instance.is_number_integer()) {
        return kTypeInteger | kTypeNumber;
    }
    if (instance.is_number()) {
        return kTypeNumber;
    }
    return 0U;
}

[[nodiscard]] bool type_matches(const nlohmann::json& instance, std::uint32_t type_mask) {
    if ((instance_type_bits(instance) & type_mask) != 0U) {
        return true;
    }
    if ((type_mask & kTypeInteger) == 0U || !instance.is_number_float()) {
        return false;
    }
    const double value = instance.get<double>();
    return std::isfinite(value) && std::floor(value) == value;
}

[[nodiscard]] std::optional<ValidationResult>
validate_node(const SchemaDescriptor& schema, std::uint32_t index, const nlohmann::json& instance,
              const std::string& path, std::uint32_t depth);

[[nodiscard]] std::optional<ValidationResult>
check_type_and_literals(const SchemaDescriptor& schema, const NodeDescriptor& node,
                        const nlohmann::json& instance, const std::string& path) {
    if (node.type_mask != 0U && !type_matches(instance, node.type_mask)) {
        return failure(path, "type", "instance type does not match declared type");
    }
    if ((node.flags & kFlagHasConst) != 0U &&
        !literal_equals(schema, schema.literals[node.const_literal], instance)) {
        return failure(path, "const", "instance does not equal const value");
    }
    if ((node.flags & kFlagHasEnum) != 0U) {
        bool any = false;
        for (std::uint32_t i = 0; i < node.enum_count; ++i) {
            const std::uint32_t literal_index = schema.enum_literals[node.enum_offset + i];
            if (literal_equals(schema, schema.literals[literal_index], instance)) {
                any = true;
                break;
            }
        }
        if (!any) {
            return failure(path, "enum", "value is not in enum");
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<ValidationResult>
check_number(const NodeDescriptor& node, const nlohmann::json& instance, const std::string& path) {
    if (!instance.is_number()) {
        return std::nullopt;
    }
    const double value = instance.get<double>();
    if ((node.flags & kFlagHasMinimum) != 0U && value < node.minimum) {
        return failure(path, "minimum", "value is below minimum");
    }
    if ((node.flags & kFlagHasMaximum) != 0U && value > node.maximum) {
        return failure(path, "maximum", "value is above maximum");
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<ValidationResult> check_string(const SchemaDescriptor& schema,
                                                           const NodeDescriptor& node,
                                                           const nlohmann::json& instance,
                                                           const std::string& path) {
    if (!instance.is_string()) {
        return std::nullopt;
    }
    const std::string& text = instance.get_ref<const std::string&>();
    if ((node.flags & kFlagHasMinLength) != 0U && text.size() < node.min_length) {
        return failure(path, "minLength", "string is shorter than minLength");
    }
    if ((node.flags & kFlagHasMaxLength) != 0U && text.size() > node.max_length) {
        return failure(path, "maxLength", "string is longer than maxLength");
    }
    if ((node.flags & kFlagHasPattern) != 0U) {
        const std::string pattern(string_at(schema, node.pattern_string));
        const std::regex expression(pattern, std::regex::ECMAScript);
        if (!std::regex_search(text, expression)) {
            return failure(path, "pattern", "string does not match pattern");
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<ValidationResult>
check_array(const SchemaDescriptor& schema, const NodeDescriptor& node,
            const nlohmann::json& instance, const std::string& path, std::uint32_t depth) {
    if (!instance.is_array()) {
        return std::nullopt;
    }
    const std::size_t size = instance.size();
    if ((node.flags & kFlagHasMinItems) != 0U && size < node.min_items) {
        return failure(path, "minItems", "array has fewer items than minItems");
    }
    if ((node.flags & kFlagHasMaxItems) != 0U && size > node.max_items) {
        return failure(path, "maxItems", "array has more items than maxItems");
    }
    for (std::uint32_t i = 0; i < node.prefix_count && i < size; ++i) {
        const std::uint32_t child = schema.node_lists[node.prefix_offset + i];
        if (auto failed =
                validate_node(schema, child, instance[i], index_path(path, i), depth + 1U)) {
            return failed;
        }
    }
    if ((node.flags & kFlagHasItems) != 0U) {
        const std::size_t start = node.prefix_count;
        for (std::size_t i = start; i < size; ++i) {
            if (auto failed = validate_node(schema, node.items_node, instance[i],
                                            index_path(path, i), depth + 1U)) {
                return failed;
            }
        }
    }
    return std::nullopt;
}

[[nodiscard]] bool has_property(const SchemaDescriptor& schema, const NodeDescriptor& node,
                                std::string_view key) {
    for (std::uint32_t i = 0; i < node.property_count; ++i) {
        const PropertyDescriptor& property = schema.properties[node.property_offset + i];
        if (string_at(schema, property.name) == key) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] std::optional<ValidationResult>
check_properties(const SchemaDescriptor& schema, const NodeDescriptor& node,
                 const nlohmann::json& instance, const std::string& path, std::uint32_t depth) {
    for (std::uint32_t i = 0; i < node.property_count; ++i) {
        const PropertyDescriptor& property = schema.properties[node.property_offset + i];
        const std::string name(string_at(schema, property.name));
        const auto it = instance.find(name);
        if (it != instance.end()) {
            if (auto failed =
                    validate_node(schema, property.node, *it, child_path(path, name), depth + 1U)) {
                return failed;
            }
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<ValidationResult>
check_additional(const SchemaDescriptor& schema, const NodeDescriptor& node,
                 const nlohmann::json& instance, const std::string& path, std::uint32_t depth) {
    if (node.additional_mode == 0U) {
        return std::nullopt;
    }
    for (const auto& [key, value] : instance.items()) {
        if (has_property(schema, node, key)) {
            continue;
        }
        if (node.additional_mode == 1U) {
            return failure(path, "additionalProperties",
                           "additional property '" + key + "' is not allowed");
        }
        if (auto failed = validate_node(schema, node.additional_node, value, child_path(path, key),
                                        depth + 1U)) {
            return failed;
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<ValidationResult>
check_object(const SchemaDescriptor& schema, const NodeDescriptor& node,
             const nlohmann::json& instance, const std::string& path, std::uint32_t depth) {
    if (!instance.is_object()) {
        return std::nullopt;
    }
    for (std::uint32_t i = 0; i < node.required_count; ++i) {
        const std::string name(string_at(schema, schema.required_names[node.required_offset + i]));
        if (instance.find(name) == instance.end()) {
            return failure(path, "required", "missing required property '" + name + "'");
        }
    }
    if (auto failed = check_properties(schema, node, instance, path, depth)) {
        return failed;
    }
    return check_additional(schema, node, instance, path, depth);
}

[[nodiscard]] std::optional<ValidationResult>
check_branches(const SchemaDescriptor& schema, const NodeDescriptor& node,
               const nlohmann::json& instance, const std::string& path, std::uint32_t depth) {
    for (std::uint32_t i = 0; i < node.allof_count; ++i) {
        const std::uint32_t child = schema.node_lists[node.allof_offset + i];
        if (auto failed = validate_node(schema, child, instance, path, depth + 1U)) {
            return failed;
        }
    }
    if (node.anyof_count > 0U) {
        bool any = false;
        for (std::uint32_t i = 0; i < node.anyof_count; ++i) {
            const std::uint32_t child = schema.node_lists[node.anyof_offset + i];
            if (!validate_node(schema, child, instance, path, depth + 1U)) {
                any = true;
                break;
            }
        }
        if (!any) {
            return failure(path, "anyOf", "value does not match any branch");
        }
    }
    if (node.oneof_count > 0U) {
        std::uint32_t valid = 0;
        for (std::uint32_t i = 0; i < node.oneof_count; ++i) {
            const std::uint32_t child = schema.node_lists[node.oneof_offset + i];
            if (!validate_node(schema, child, instance, path, depth + 1U)) {
                ++valid;
                if (valid > 1U) {
                    break;
                }
            }
        }
        if (valid != 1U) {
            return failure(path, "oneOf", "value does not match exactly one branch");
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<ValidationResult>
validate_node(const SchemaDescriptor& schema, std::uint32_t index, const nlohmann::json& instance,
              const std::string& path, std::uint32_t depth) {
    if (index == kNoIndex || index >= schema.node_count) {
        return failure(path, "schema", "descriptor node index is invalid");
    }
    if (depth > kMaxRefDepth) {
        return failure(path, "$ref", "reference expansion depth exceeded");
    }
    const NodeDescriptor& node = node_at(schema, index);
    if ((node.flags & kFlagHasRef) != 0U) {
        if (auto failed = validate_node(schema, node.ref_node, instance, path, depth + 1U)) {
            return failed;
        }
    }
    if (auto failed = check_type_and_literals(schema, node, instance, path)) {
        return failed;
    }
    if (auto failed = check_number(node, instance, path)) {
        return failed;
    }
    if (auto failed = check_string(schema, node, instance, path)) {
        return failed;
    }
    if (auto failed = check_array(schema, node, instance, path, depth)) {
        return failed;
    }
    if (auto failed = check_object(schema, node, instance, path, depth)) {
        return failed;
    }
    return check_branches(schema, node, instance, path, depth);
}

} // namespace

const SchemaDescriptor* find_schema(std::string_view id) noexcept {
    for (std::size_t i = 0; i < kSchemaCount; ++i) {
        if (kSchemas[i].id == id) {
            return &kSchemas[i];
        }
    }
    return nullptr;
}

ValidationResult validate_document(const SchemaDescriptor& schema, const nlohmann::json& instance) {
    if (schema.root_node >= schema.node_count) {
        return failure("$", "schema", "descriptor root node is invalid");
    }
    if (auto failed = validate_node(schema, schema.root_node, instance, "",
                                    schema.root_node == 0U ? 0U : 1U)) {
        return *failed;
    }
    return {};
}

ValidationResult validate_json(std::string_view schema_id, const nlohmann::json& instance) {
    const SchemaDescriptor* schema = find_schema(schema_id);
    if (schema == nullptr) {
        return failure("$", "schema",
                       "no generated descriptor for schema '" + std::string(schema_id) + "'");
    }
    return validate_document(*schema, instance);
}

std::string format_failure(std::string_view schema_id, std::string_view source,
                           const ValidationResult& result) {
    std::string out = "json-schema conformance failure: schema=" + std::string(schema_id) +
                      " source=" + std::string(source) +
                      " path=" + (result.path.empty() ? "$" : result.path) +
                      " keyword=" + result.keyword;
    if (!result.message.empty()) {
        out += ": " + result.message;
    }
    return out;
}

} // namespace nexigen::tools::contracts
