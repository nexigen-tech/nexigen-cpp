// nexigen::core — shared private JSON-schema validation runtime (ADR 0123).
//
// Single compiled definition of the validation engine that owner-generated
// production headers previously copied inline. Cold-path only; never throw
// under JSON_NOEXCEPTION=1 and never read external files or invoke Python.

#include <nexigen/core/json_field.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <regex>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace nexigen::core::detail::json_schema {
namespace {

struct PathBuffer {
    char data[sizeof(ValidationFailure::path)]{};
    std::size_t size{0};

    void append_key(std::string_view key) noexcept {
        constexpr std::size_t cap = sizeof(data);
        if (size != 0U && size < cap - 1U) {
            data[size++] = '.';
        }
        for (const char c : key) {
            if (size >= cap - 1U) {
                break;
            }
            data[size++] = c;
        }
        data[size] = '\0';
    }

    void append_index(std::size_t index) noexcept {
        constexpr std::size_t cap = sizeof(data);
        char digits[24]{};
        std::size_t count = 0;
        do {
            digits[count++] = static_cast<char>('0' + (index % 10U));
            index /= 10U;
        } while (index != 0U && count < sizeof(digits));
        if (size < cap - 1U) {
            data[size++] = '[';
        }
        while (count != 0U) {
            if (size >= cap - 1U) {
                break;
            }
            data[size++] = digits[--count];
        }
        if (size < cap - 1U) {
            data[size++] = ']';
        }
        data[size] = '\0';
    }
};

bool fail(ValidationFailure& failure, const PathBuffer& path, std::string_view keyword) noexcept {
    const std::size_t path_size =
        path.size < sizeof(failure.path) ? path.size : sizeof(failure.path) - 1U;
    for (std::size_t i = 0; i < path_size; ++i) {
        failure.path[i] = path.data[i];
    }
    failure.path[path_size] = '\0';
    if (path_size == 0U) {
        failure.path[0] = '$';
        failure.path[1] = '\0';
    }
    const std::size_t keyword_size =
        keyword.size() < sizeof(failure.keyword) ? keyword.size() : sizeof(failure.keyword) - 1U;
    for (std::size_t i = 0; i < keyword_size; ++i) {
        failure.keyword[i] = keyword[i];
    }
    failure.keyword[keyword_size] = '\0';
    return false;
}

const NodeDescriptor& node_at(const SchemaDescriptor& schema, std::uint32_t index) noexcept {
    return schema.nodes[index];
}

std::string_view string_at(const SchemaDescriptor& schema, std::uint32_t index) noexcept {
    return schema.strings[index];
}

bool literal_equals(const SchemaDescriptor& schema, const LiteralDescriptor& literal,
                    const nlohmann::json& instance) noexcept {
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

std::uint32_t instance_type_bits(const nlohmann::json& instance) noexcept {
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

bool type_matches(const nlohmann::json& instance, std::uint32_t type_mask) noexcept {
    if ((instance_type_bits(instance) & type_mask) != 0U) {
        return true;
    }
    if ((type_mask & kTypeInteger) == 0U || !instance.is_number_float()) {
        return false;
    }
    const double value = instance.get<double>();
    return std::isfinite(value) && std::floor(value) == value;
}

bool has_property(const SchemaDescriptor& schema, const NodeDescriptor& node,
                  std::string_view key) noexcept {
    for (std::uint32_t i = 0; i < node.property_count; ++i) {
        const PropertyDescriptor& property = schema.properties[node.property_offset + i];
        if (string_at(schema, property.name) == key) {
            return true;
        }
    }
    return false;
}

bool validate_node(const SchemaDescriptor& schema, std::uint32_t index,
                   const nlohmann::json& instance, const PathBuffer& path,
                   ValidationFailure& failure, std::uint32_t depth, bool relax_required) noexcept;

bool check_type_and_literals(const SchemaDescriptor& schema, const NodeDescriptor& node,
                             const nlohmann::json& instance, const PathBuffer& path,
                             ValidationFailure& failure) noexcept {
    if (node.type_mask != 0U && !type_matches(instance, node.type_mask)) {
        return fail(failure, path, "type");
    }
    if ((node.flags & kFlagHasConst) != 0U &&
        !literal_equals(schema, schema.literals[node.const_literal], instance)) {
        return fail(failure, path, "const");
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
            return fail(failure, path, "enum");
        }
    }
    return true;
}

bool check_number(const NodeDescriptor& node, const nlohmann::json& instance,
                  const PathBuffer& path, ValidationFailure& failure) noexcept {
    if (!instance.is_number()) {
        return true;
    }
    const double value = instance.get<double>();
    if ((node.flags & kFlagHasMinimum) != 0U && value < node.minimum) {
        return fail(failure, path, "minimum");
    }
    if ((node.flags & kFlagHasMaximum) != 0U && value > node.maximum) {
        return fail(failure, path, "maximum");
    }
    return true;
}

bool check_string(const SchemaDescriptor& schema, const NodeDescriptor& node,
                  const nlohmann::json& instance, const PathBuffer& path,
                  ValidationFailure& failure) noexcept {
    if (!instance.is_string()) {
        return true;
    }
    const std::string& text = instance.get_ref<const std::string&>();
    if ((node.flags & kFlagHasMinLength) != 0U && text.size() < node.min_length) {
        return fail(failure, path, "minLength");
    }
    if ((node.flags & kFlagHasMaxLength) != 0U && text.size() > node.max_length) {
        return fail(failure, path, "maxLength");
    }
    if ((node.flags & kFlagHasPattern) != 0U) {
        const std::string pattern(string_at(schema, node.pattern_string));
        const std::regex expression(pattern, std::regex::ECMAScript);
        if (!std::regex_search(text, expression)) {
            return fail(failure, path, "pattern");
        }
    }
    return true;
}

bool check_array(const SchemaDescriptor& schema, const NodeDescriptor& node,
                 const nlohmann::json& instance, const PathBuffer& path, ValidationFailure& failure,
                 std::uint32_t depth, bool relax_required) noexcept {
    if (!instance.is_array()) {
        return true;
    }
    const std::size_t size = instance.size();
    if ((node.flags & kFlagHasMinItems) != 0U && size < node.min_items) {
        return fail(failure, path, "minItems");
    }
    if ((node.flags & kFlagHasMaxItems) != 0U && size > node.max_items) {
        return fail(failure, path, "maxItems");
    }
    for (std::uint32_t i = 0; i < node.prefix_count && i < size; ++i) {
        const std::uint32_t child = schema.node_lists[node.prefix_offset + i];
        PathBuffer child_path = path;
        child_path.append_index(i);
        if (!validate_node(schema, child, instance[i], child_path, failure, depth + 1U,
                           relax_required)) {
            return false;
        }
    }
    if ((node.flags & kFlagHasItems) != 0U) {
        const std::size_t start = node.prefix_count;
        for (std::size_t i = start; i < size; ++i) {
            PathBuffer child_path = path;
            child_path.append_index(i);
            if (!validate_node(schema, node.items_node, instance[i], child_path, failure,
                               depth + 1U, relax_required)) {
                return false;
            }
        }
    }
    return true;
}

bool check_properties(const SchemaDescriptor& schema, const NodeDescriptor& node,
                      const nlohmann::json& instance, const PathBuffer& path,
                      ValidationFailure& failure, std::uint32_t depth,
                      bool relax_required) noexcept {
    for (std::uint32_t i = 0; i < node.property_count; ++i) {
        const PropertyDescriptor& property = schema.properties[node.property_offset + i];
        const std::string_view name = string_at(schema, property.name);
        const auto it = instance.find(std::string(name));
        if (it != instance.end()) {
            PathBuffer child_path = path;
            child_path.append_key(name);
            if (!validate_node(schema, property.node, *it, child_path, failure, depth + 1U,
                               relax_required)) {
                return false;
            }
        }
    }
    return true;
}

bool check_additional(const SchemaDescriptor& schema, const NodeDescriptor& node,
                      const nlohmann::json& instance, const PathBuffer& path,
                      ValidationFailure& failure, std::uint32_t depth,
                      bool relax_required) noexcept {
    if (node.additional_mode == 0U) {
        return true;
    }
    for (const auto& [key, value] : instance.items()) {
        if (has_property(schema, node, key)) {
            continue;
        }
        if (node.additional_mode == 1U) {
            return fail(failure, path, "additionalProperties");
        }
        PathBuffer child_path = path;
        child_path.append_key(key);
        if (!validate_node(schema, node.additional_node, value, child_path, failure, depth + 1U,
                           relax_required)) {
            return false;
        }
    }
    return true;
}

bool check_object(const SchemaDescriptor& schema, const NodeDescriptor& node,
                  const nlohmann::json& instance, const PathBuffer& path,
                  ValidationFailure& failure, std::uint32_t depth, bool relax_required) noexcept {
    if (!instance.is_object()) {
        return true;
    }
    if (!relax_required) {
        for (std::uint32_t i = 0; i < node.required_count; ++i) {
            const std::string_view name =
                string_at(schema, schema.required_names[node.required_offset + i]);
            if (instance.find(std::string(name)) == instance.end()) {
                return fail(failure, path, "required");
            }
        }
    }
    if (!check_properties(schema, node, instance, path, failure, depth, relax_required)) {
        return false;
    }
    return check_additional(schema, node, instance, path, failure, depth, relax_required);
}

bool check_branches(const SchemaDescriptor& schema, const NodeDescriptor& node,
                    const nlohmann::json& instance, const PathBuffer& path,
                    ValidationFailure& failure, std::uint32_t depth, bool relax_required) noexcept {
    for (std::uint32_t i = 0; i < node.allof_count; ++i) {
        const std::uint32_t child = schema.node_lists[node.allof_offset + i];
        if (!validate_node(schema, child, instance, path, failure, depth + 1U, relax_required)) {
            return false;
        }
    }
    if (node.anyof_count > 0U) {
        bool any = false;
        for (std::uint32_t i = 0; i < node.anyof_count; ++i) {
            const std::uint32_t child = schema.node_lists[node.anyof_offset + i];
            ValidationFailure scratch{};
            if (validate_node(schema, child, instance, path, scratch, depth + 1U, relax_required)) {
                any = true;
                break;
            }
        }
        if (!any) {
            return fail(failure, path, "anyOf");
        }
    }
    if (node.oneof_count > 0U) {
        std::uint32_t valid = 0;
        for (std::uint32_t i = 0; i < node.oneof_count; ++i) {
            const std::uint32_t child = schema.node_lists[node.oneof_offset + i];
            ValidationFailure scratch{};
            if (validate_node(schema, child, instance, path, scratch, depth + 1U, relax_required)) {
                ++valid;
                if (valid > 1U) {
                    break;
                }
            }
        }
        if (valid != 1U) {
            return fail(failure, path, "oneOf");
        }
    }
    return true;
}

bool validate_node(const SchemaDescriptor& schema, std::uint32_t index,
                   const nlohmann::json& instance, const PathBuffer& path,
                   ValidationFailure& failure, std::uint32_t depth, bool relax_required) noexcept {
    if (index == kNoIndex || index >= schema.node_count) {
        return fail(failure, path, "schema");
    }
    if (depth > kMaxRefDepth) {
        return fail(failure, path, "$ref");
    }
    const NodeDescriptor& node = node_at(schema, index);
    if ((node.flags & kFlagHasRef) != 0U && !validate_node(schema, node.ref_node, instance, path,
                                                           failure, depth + 1U, relax_required)) {
        return false;
    }
    if (!check_type_and_literals(schema, node, instance, path, failure)) {
        return false;
    }
    if (!check_number(node, instance, path, failure)) {
        return false;
    }
    if (!check_string(schema, node, instance, path, failure)) {
        return false;
    }
    if (!check_array(schema, node, instance, path, failure, depth, relax_required)) {
        return false;
    }
    if (!check_object(schema, node, instance, path, failure, depth, relax_required)) {
        return false;
    }
    return check_branches(schema, node, instance, path, failure, depth, relax_required);
}

void lowercase_node_text(nlohmann::json& node) noexcept {
    auto* text = node.get_ptr<nlohmann::json::string_t*>();
    if (text == nullptr) {
        return;
    }
    for (char& c : *text) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
}

std::string_view path_segment_key(std::string_view segment, bool& is_array) noexcept {
    is_array = segment.size() >= 2U && segment.substr(segment.size() - 2U) == "[]";
    return is_array ? segment.substr(0U, segment.size() - 2U) : segment;
}

void normalize_lowercase_path_impl(nlohmann::json& node, std::string_view path) noexcept;

void normalize_array_children(nlohmann::json& node, std::string_view rest) noexcept {
    if (!node.is_array()) {
        return;
    }
    for (auto& item : node) {
        normalize_lowercase_path_impl(item, rest);
    }
}

void normalize_lowercase_path_impl(nlohmann::json& node, std::string_view path) noexcept {
    if (path.empty()) {
        lowercase_node_text(node);
        return;
    }
    const std::size_t dot = path.find('.');
    const std::string_view segment = dot == std::string_view::npos ? path : path.substr(0U, dot);
    const std::string_view rest =
        dot == std::string_view::npos ? std::string_view{} : path.substr(dot + 1U);
    bool is_array = false;
    const std::string_view key = path_segment_key(segment, is_array);
    if (key.empty()) {
        normalize_array_children(node, rest);
        return;
    }
    if (!node.is_object()) {
        return;
    }
    for (auto& [name, child] : node.items()) {
        if (name != key) {
            continue;
        }
        if (is_array) {
            normalize_array_children(child, rest);
        } else {
            normalize_lowercase_path_impl(child, rest);
        }
        return;
    }
}

} // namespace

bool validate_descriptor(const SchemaDescriptor& schema, const nlohmann::json& instance,
                         ValidationFailure& failure, bool relax_required) noexcept {
    if (schema.root_node >= schema.node_count) {
        PathBuffer root{};
        return fail(failure, root, "schema");
    }
    PathBuffer root{};
    return validate_node(schema, schema.root_node, instance, root, failure,
                         schema.root_node == 0U ? 0U : 1U, relax_required);
}

void normalize_lowercase_path(nlohmann::json& node, std::string_view path) noexcept {
    normalize_lowercase_path_impl(node, path);
}

} // namespace nexigen::core::detail::json_schema
