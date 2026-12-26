// Test-only descriptor-vs-schema metadata drift checker (ADR 0109).
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/tools/contracts/json_schema_validator.hpp>

namespace nexigen::test_support {

namespace contracts = nexigen::tools::contracts;

inline std::string boolean_literal_mismatch(const contracts::LiteralDescriptor& literal,
                                            const nlohmann::json& value) {
    if (!value.is_boolean() || value.get<bool>() != literal.bool_value) {
        return "boolean literal differs";
    }
    return {};
}

inline std::string integer_literal_mismatch(const contracts::LiteralDescriptor& literal,
                                            const nlohmann::json& value) {
    if (!value.is_number_integer() && !value.is_number_unsigned()) {
        return "integer literal type differs";
    }
    if (value.is_number_unsigned()) {
        if (literal.int_value < 0 ||
            value.get<std::uint64_t>() != static_cast<std::uint64_t>(literal.int_value)) {
            return "integer literal value differs";
        }
        return {};
    }
    if (value.get<std::int64_t>() != literal.int_value) {
        return "integer literal value differs";
    }
    return {};
}

inline std::string number_literal_mismatch(const contracts::LiteralDescriptor& literal,
                                           const nlohmann::json& value) {
    if (!value.is_number() || value.get<double>() != literal.number_value) {
        return "number literal value differs";
    }
    return {};
}

inline std::string string_literal_mismatch(const contracts::SchemaDescriptor& schema,
                                           const contracts::LiteralDescriptor& literal,
                                           const nlohmann::json& value) {
    if (!value.is_string() ||
        value.get_ref<const std::string&>() != schema.strings[literal.string_index]) {
        return "string literal value differs";
    }
    return {};
}

inline std::string literal_mismatch(const contracts::SchemaDescriptor& schema,
                                    const contracts::LiteralDescriptor& literal,
                                    const nlohmann::json& value) {
    switch (literal.kind) {
        case contracts::LiteralKind::null_value:
            return value.is_null() ? std::string{} : "expected null literal";
        case contracts::LiteralKind::boolean: return boolean_literal_mismatch(literal, value);
        case contracts::LiteralKind::integer: return integer_literal_mismatch(literal, value);
        case contracts::LiteralKind::number:  return number_literal_mismatch(literal, value);
        case contracts::LiteralKind::string:  return string_literal_mismatch(schema, literal, value);
    }
    return "unknown literal kind";
}

inline std::uint32_t schema_type_mask(const nlohmann::json& schema) {
    if (!schema.contains("type")) {
        return 0U;
    }
    const auto add = [](const std::string& type) -> std::uint32_t {
        if (type == "object") return contracts::kTypeObject;
        if (type == "array") return contracts::kTypeArray;
        if (type == "string") return contracts::kTypeString;
        if (type == "integer") return contracts::kTypeInteger;
        if (type == "number") return contracts::kTypeNumber;
        if (type == "boolean") return contracts::kTypeBoolean;
        if (type == "null") return contracts::kTypeNull;
        return 0U;
    };
    const nlohmann::json& declared = schema["type"];
    if (declared.is_string()) {
        return add(declared.get<std::string>());
    }
    std::uint32_t mask = 0U;
    for (const auto& item : declared) {
        mask |= add(item.get<std::string>());
    }
    return mask;
}

inline std::string check_descriptor_node(const contracts::SchemaDescriptor& descriptor,
                                         const nlohmann::json& schema_root,
                                         std::uint32_t node_index,
                                         const nlohmann::json& schema_node,
                                         const std::string& field, std::uint32_t depth);

inline std::string check_double_bound(const contracts::NodeDescriptor& node,
                                      const nlohmann::json& schema_node, const char* key,
                                      std::uint32_t flag, double actual, const std::string& field) {
    const bool expected = schema_node.contains(key);
    if (((node.flags & flag) != 0U) != expected) {
        return field + ": " + key + " presence differs";
    }
    if (!expected) {
        return {};
    }
    const double wanted = schema_node[key].get<double>();
    if (std::fabs(wanted - actual) > 1e-12) {
        return field + ": " + key + " value differs";
    }
    return {};
}

inline std::string check_uint_bound(const contracts::NodeDescriptor& node,
                                    const nlohmann::json& schema_node, const char* key,
                                    std::uint32_t flag, std::uint32_t actual,
                                    const std::string& field) {
    const bool expected = schema_node.contains(key);
    if (((node.flags & flag) != 0U) != expected) {
        return field + ": " + key + " presence differs";
    }
    if (expected && schema_node[key].get<std::uint64_t>() != actual) {
        return field + ": " + key + " value differs";
    }
    return {};
}

inline std::string check_number_bounds(const contracts::NodeDescriptor& node,
                                       const nlohmann::json& schema_node,
                                       const std::string& field) {
    for (const auto& [key, flag, actual] :
         {std::tuple{"minimum", contracts::kFlagHasMinimum, node.minimum},
          std::tuple{"maximum", contracts::kFlagHasMaximum, node.maximum}}) {
        const std::string error = check_double_bound(node, schema_node, key, flag, actual, field);
        if (!error.empty()) {
            return error;
        }
    }
    for (const auto& [key, flag, actual] :
         {std::tuple{"minLength", contracts::kFlagHasMinLength, node.min_length},
          std::tuple{"maxLength", contracts::kFlagHasMaxLength, node.max_length},
          std::tuple{"minItems", contracts::kFlagHasMinItems, node.min_items},
          std::tuple{"maxItems", contracts::kFlagHasMaxItems, node.max_items}}) {
        const std::string error = check_uint_bound(node, schema_node, key, flag, actual, field);
        if (!error.empty()) {
            return error;
        }
    }
    return {};
}

inline std::string check_const_literal(const contracts::SchemaDescriptor& descriptor,
                                       const contracts::NodeDescriptor& node,
                                       const nlohmann::json& schema_node,
                                       const std::string& field) {
    const bool expected = (node.flags & contracts::kFlagHasConst) != 0U;
    if (expected != schema_node.contains("const")) {
        return field + (expected ? ": const present in descriptor but not schema"
                                 : ": const missing from descriptor");
    }
    if (!expected) {
        return {};
    }
    const std::string error =
        literal_mismatch(descriptor, descriptor.literals[node.const_literal], schema_node["const"]);
    return error.empty() ? error : field + ": " + error;
}

inline std::string check_enum_literals(const contracts::SchemaDescriptor& descriptor,
                                       const contracts::NodeDescriptor& node,
                                       const nlohmann::json& schema_node,
                                       const std::string& field) {
    const bool expected = schema_node.contains("enum");
    if (((node.flags & contracts::kFlagHasEnum) != 0U) != expected) {
        return field + ": enum presence differs";
    }
    if (!expected) {
        return {};
    }
    const auto& values = schema_node["enum"];
    if (values.size() != node.enum_count) {
        return field + ": enum count differs";
    }
    for (const auto& value : values) {
        bool matched = false;
        for (std::uint32_t i = 0; i < node.enum_count; ++i) {
            const std::uint32_t li = descriptor.enum_literals[node.enum_offset + i];
            if (literal_mismatch(descriptor, descriptor.literals[li], value).empty()) {
                matched = true;
                break;
            }
        }
        if (!matched) {
            return field + ": enum value missing from descriptor";
        }
    }
    return {};
}

inline std::string check_pattern(const contracts::SchemaDescriptor& descriptor,
                                 const contracts::NodeDescriptor& node,
                                 const nlohmann::json& schema_node, const std::string& field) {
    if (schema_node.contains("pattern")) {
        if ((node.flags & contracts::kFlagHasPattern) == 0U ||
            descriptor.strings[node.pattern_string] != schema_node["pattern"].get<std::string>()) {
            return field + ": pattern differs";
        }
        return {};
    }
    if ((node.flags & contracts::kFlagHasPattern) != 0U) {
        return field + ": pattern present in descriptor but not schema";
    }
    return {};
}

inline std::string check_literals(const contracts::SchemaDescriptor& descriptor,
                                  const contracts::NodeDescriptor& node,
                                  const nlohmann::json& schema_node, const std::string& field) {
    for (const std::string& error : {check_const_literal(descriptor, node, schema_node, field),
                                     check_enum_literals(descriptor, node, schema_node, field),
                                     check_pattern(descriptor, node, schema_node, field)}) {
        if (!error.empty()) {
            return error;
        }
    }
    return {};
}

inline std::string check_properties_and_required(const contracts::SchemaDescriptor& descriptor,
                                                 const contracts::NodeDescriptor& node,
                                                 const nlohmann::json& schema_root,
                                                 const nlohmann::json& schema_node,
                                                 const std::string& field, std::uint32_t depth) {
    const std::size_t expected_fields =
        schema_node.contains("properties") ? schema_node["properties"].size() : 0U;
    if (node.property_count != expected_fields) {
        return field + ": property count differs";
    }
    if (expected_fields > 0U) {
        for (const auto& [name, child] : schema_node["properties"].items()) {
            bool found = false;
            for (std::uint32_t i = 0; i < node.property_count; ++i) {
                const contracts::PropertyDescriptor& property =
                    descriptor.properties[node.property_offset + i];
                if (descriptor.strings[property.name] != name) {
                    continue;
                }
                found = true;
                const std::string error = check_descriptor_node(
                    descriptor, schema_root, property.node, child, field + "." + name, depth + 1U);
                if (!error.empty()) {
                    return error;
                }
            }
            if (!found) {
                return field + "." + name + ": property missing from descriptor";
            }
        }
    }
    const std::size_t expected_required =
        schema_node.contains("required") ? schema_node["required"].size() : 0U;
    if (node.required_count != expected_required) {
        return field + ": required count differs";
    }
    for (std::size_t i = 0; i < expected_required; ++i) {
        const std::uint32_t name_index = descriptor.required_names[node.required_offset + i];
        if (descriptor.strings[name_index] != schema_node["required"][i].get<std::string>()) {
            return field + ": required field differs";
        }
    }
    return {};
}

inline std::string check_node_list(const contracts::SchemaDescriptor& descriptor,
                                   const nlohmann::json& schema_root,
                                   const nlohmann::json& schema_node, const char* key,
                                   std::uint32_t offset, std::uint32_t count,
                                   const std::string& field, std::uint32_t depth) {
    const std::size_t expected = schema_node.contains(key) ? schema_node[key].size() : 0U;
    if (count != expected) {
        return field + ": " + key + " count differs";
    }
    for (std::size_t i = 0; i < expected; ++i) {
        const std::uint32_t child = descriptor.node_lists[offset + i];
        const std::string error =
            check_descriptor_node(descriptor, schema_root, child, schema_node[key][i],
                                  field + "." + key + "[" + std::to_string(i) + "]", depth + 1U);
        if (!error.empty()) {
            return error;
        }
    }
    return {};
}

inline std::string check_node_lists(const contracts::SchemaDescriptor& descriptor,
                                    const contracts::NodeDescriptor& node,
                                    const nlohmann::json& schema_root,
                                    const nlohmann::json& schema_node, const std::string& field,
                                    std::uint32_t depth) {
    for (const auto& [key, offset, count] :
         {std::tuple{"prefixItems", node.prefix_offset, node.prefix_count},
          std::tuple{"oneOf", node.oneof_offset, node.oneof_count},
          std::tuple{"anyOf", node.anyof_offset, node.anyof_count},
          std::tuple{"allOf", node.allof_offset, node.allof_count}}) {
        const std::string error =
            check_node_list(descriptor, schema_root, schema_node, key, offset, count, field, depth);
        if (!error.empty()) {
            return error;
        }
    }
    return {};
}

inline std::string decode_pointer_token(std::string_view token) {
    std::string decoded;
    decoded.reserve(token.size());
    for (std::size_t i = 0; i < token.size(); ++i) {
        if (token[i] == '~' && i + 1U < token.size() &&
            (token[i + 1U] == '0' || token[i + 1U] == '1')) {
            decoded.push_back(token[i + 1U] == '1' ? '/' : '~');
            ++i;
        } else {
            decoded.push_back(token[i]);
        }
    }
    return decoded;
}

inline const nlohmann::json* resolve_ref_target(const nlohmann::json& schema_root,
                                                const std::string& ref) {
    const nlohmann::json* target = &schema_root;
    std::size_t start = 2U;
    while (start <= ref.size()) {
        const std::size_t slash = ref.find('/', start);
        const std::string token = decode_pointer_token(
            ref.substr(start, slash == std::string::npos ? std::string::npos : slash - start));
        if (target->is_object()) {
            const auto it = target->find(token);
            if (it == target->end()) {
                return nullptr;
            }
            target = &(*it);
        } else if (target->is_array()) {
            const auto index = std::stoul(token);
            if (index >= target->size()) {
                return nullptr;
            }
            target = &(*target)[index];
        } else {
            return nullptr;
        }
        if (slash == std::string::npos) {
            break;
        }
        start = slash + 1U;
    }
    return target;
}

inline std::string check_ref(const contracts::SchemaDescriptor& descriptor,
                             const contracts::NodeDescriptor& node,
                             const nlohmann::json& schema_root, const nlohmann::json& schema_node,
                             const std::string& field, std::uint32_t depth) {
    if (!schema_node.contains("$ref")) {
        if ((node.flags & contracts::kFlagHasRef) != 0U) {
            return field + ": $ref present in descriptor but not schema";
        }
        return {};
    }
    if ((node.flags & contracts::kFlagHasRef) == 0U || node.ref_node >= descriptor.node_count) {
        return field + ": $ref missing from descriptor";
    }
    const nlohmann::json* target =
        resolve_ref_target(schema_root, schema_node["$ref"].get<std::string>());
    if (target == nullptr) {
        return field + ": unresolved $ref in schema";
    }
    return check_descriptor_node(descriptor, schema_root, node.ref_node, *target, field + ".$ref",
                                 depth + 1U);
}

inline std::string check_items(const contracts::SchemaDescriptor& descriptor,
                               const contracts::NodeDescriptor& node,
                               const nlohmann::json& schema_root, const nlohmann::json& schema_node,
                               const std::string& field, std::uint32_t depth) {
    const bool expected = schema_node.contains("items");
    if (((node.flags & contracts::kFlagHasItems) != 0U) != expected) {
        return field + ": items presence differs";
    }
    if (!expected) {
        return {};
    }
    return check_descriptor_node(descriptor, schema_root, node.items_node, schema_node["items"],
                                 field + ".items", depth + 1U);
}

inline std::string check_additional_properties(const contracts::SchemaDescriptor& descriptor,
                                               const contracts::NodeDescriptor& node,
                                               const nlohmann::json& schema_root,
                                               const nlohmann::json& schema_node,
                                               const std::string& field, std::uint32_t depth) {
    std::uint32_t expected_mode = 0U;
    if (schema_node.contains("additionalProperties")) {
        const nlohmann::json& additional = schema_node["additionalProperties"];
        expected_mode = additional.is_boolean() ? (additional.get<bool>() ? 0U : 1U) : 2U;
    }
    if (node.additional_mode != expected_mode) {
        return field + ": additionalProperties mode differs";
    }
    if (expected_mode != 2U) {
        return {};
    }
    return check_descriptor_node(descriptor, schema_root, node.additional_node,
                                 schema_node["additionalProperties"],
                                 field + ".additionalProperties", depth + 1U);
}

inline std::string check_descriptor_node(const contracts::SchemaDescriptor& descriptor,
                                         const nlohmann::json& schema_root,
                                         std::uint32_t node_index,
                                         const nlohmann::json& schema_node,
                                         const std::string& field, std::uint32_t depth) {
    if (depth > 128U || node_index >= descriptor.node_count) {
        return field + ": recursive or invalid descriptor node";
    }
    const contracts::NodeDescriptor& node = descriptor.nodes[node_index];
    if (node.type_mask != schema_type_mask(schema_node)) {
        return field + ": type mask differs";
    }
    for (const auto& check :
         {check_literals(descriptor, node, schema_node, field),
          check_number_bounds(node, schema_node, field),
          check_properties_and_required(descriptor, node, schema_root, schema_node, field, depth),
          check_node_lists(descriptor, node, schema_root, schema_node, field, depth),
          check_ref(descriptor, node, schema_root, schema_node, field, depth),
          check_items(descriptor, node, schema_root, schema_node, field, depth),
          check_additional_properties(descriptor, node, schema_root, schema_node, field, depth)}) {
        if (!check.empty()) {
            return check;
        }
    }
    return {};
}

} // namespace nexigen::test_support
