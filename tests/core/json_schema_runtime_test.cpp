// Focused branch tests for the shared private JSON-schema runtime (ADR 0123).
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>

namespace json_schema = nexigen::core::detail::json_schema;

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK(...)                                                                                 \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void check_literal(const json_schema::LiteralDescriptor& literal, const nlohmann::json& instance,
                   bool expected, const char* name) {
    const std::string_view strings[] = {std::string_view("abc")};
    const json_schema::LiteralDescriptor literals[] = {literal};
    json_schema::NodeDescriptor node{};
    node.flags = json_schema::kFlagHasConst;
    node.const_literal = 0U;
    const json_schema::NodeDescriptor nodes[] = {node};
    const json_schema::SchemaDescriptor schema{
        nodes,   1U, nullptr, 0U, literals, 1U, nullptr, 0U,
        nullptr, 0U, nullptr, 0U, strings,  1U, 0U,
    };
    json_schema::ValidationFailure failure{};
    const bool ok = json_schema::validate_descriptor(schema, instance, failure, false);
    ++g_checks;
    if (ok != expected) {
        ++g_failures;
        std::fprintf(stderr, "FAIL literal %s: expected %d got %d (%s/%s)\n", name,
                     expected ? 1 : 0, ok ? 1 : 0, failure.path, failure.keyword);
    }
}

void test_literal_kinds() {
    json_schema::LiteralDescriptor literal{};
    literal.kind = json_schema::LiteralKind::null_value;
    check_literal(literal, nlohmann::json(nullptr), true, "null-true");
    check_literal(literal, nlohmann::json(1), false, "null-false");

    literal = {};
    literal.kind = json_schema::LiteralKind::boolean;
    literal.bool_value = true;
    check_literal(literal, nlohmann::json(true), true, "bool-true");
    check_literal(literal, nlohmann::json(false), false, "bool-false");
    check_literal(literal, nlohmann::json("x"), false, "bool-type");

    literal = {};
    literal.kind = json_schema::LiteralKind::integer;
    literal.int_value = 5;
    check_literal(literal, nlohmann::json("not-number"), false, "int-type");
    check_literal(literal, nlohmann::json(5U), true, "int-unsigned");
    check_literal(literal, nlohmann::json(5), true, "int-signed");
    check_literal(literal, nlohmann::json(4), false, "int-signed-mismatch");
    check_literal(literal, nlohmann::json(5.0), true, "int-float-integral");
    check_literal(literal, nlohmann::json(4.5), false, "int-float-mismatch");
    check_literal(literal, nlohmann::json(7U), false, "int-unsigned-mismatch");

    literal = {};
    literal.kind = json_schema::LiteralKind::integer;
    literal.int_value = -1;
    check_literal(literal, nlohmann::json(1U), false, "int-negative-unsigned");

    literal = {};
    literal.kind = json_schema::LiteralKind::number;
    literal.number_value = 2.5;
    check_literal(literal, nlohmann::json(2.5), true, "number-true");
    check_literal(literal, nlohmann::json(2.25), false, "number-false");
    check_literal(literal, nlohmann::json("x"), false, "number-type");

    literal = {};
    literal.kind = json_schema::LiteralKind::string;
    literal.string_index = 0U;
    check_literal(literal, nlohmann::json("abc"), true, "string-true");
    check_literal(literal, nlohmann::json("def"), false, "string-false");

    literal = {};
    literal.kind = static_cast<json_schema::LiteralKind>(99U);
    check_literal(literal, nlohmann::json(1), false, "invalid-kind");
}

void test_type_bits_and_bounds() {
    json_schema::NodeDescriptor node{};
    node.type_mask = json_schema::kTypeObject;
    const json_schema::NodeDescriptor nodes[] = {node};
    const json_schema::SchemaDescriptor schema{
        nodes, 1U, nullptr, 0U, nullptr, 0U, nullptr, 0U, nullptr, 0U, nullptr, 0U, nullptr, 0U, 0U,
    };
    json_schema::ValidationFailure failure{};
    const nlohmann::json discarded(nlohmann::json::value_t::discarded);
    CHECK(!json_schema::validate_descriptor(schema, discarded, failure, false));
    CHECK(std::string_view(failure.keyword) == "type");

    node = {};
    node.type_mask = json_schema::kTypeArray;
    node.flags = json_schema::kFlagHasMinItems;
    node.min_items = 1U;
    const json_schema::NodeDescriptor array_nodes[] = {node};
    const json_schema::SchemaDescriptor array_schema{
        array_nodes, 1U, nullptr, 0U, nullptr, 0U, nullptr, 0U,
        nullptr,     0U, nullptr, 0U, nullptr, 0U, 0U,
    };
    CHECK(!json_schema::validate_descriptor(array_schema, nlohmann::json::array(), failure, false));
    CHECK(std::string_view(failure.keyword) == "minItems");
    CHECK(
        json_schema::validate_descriptor(array_schema, nlohmann::json::array({1}), failure, false));
}

void test_oneof_and_invalid_nodes() {
    json_schema::NodeDescriptor nodes[3]{};
    nodes[0].oneof_offset = 0U;
    nodes[0].oneof_count = 2U;
    nodes[1].type_mask = json_schema::kTypeInteger;
    nodes[2].type_mask = json_schema::kTypeString;
    const std::uint32_t node_lists[] = {1U, 2U};
    const json_schema::SchemaDescriptor schema{
        nodes,   3U, nullptr, 0U, nullptr, 0U, node_lists, 2U,
        nullptr, 0U, nullptr, 0U, nullptr, 0U, 0U,
    };
    json_schema::ValidationFailure failure{};
    CHECK(json_schema::validate_descriptor(schema, nlohmann::json(1), failure, false));
    CHECK(!json_schema::validate_descriptor(schema, nlohmann::json(true), failure, false));
    CHECK(std::string_view(failure.keyword) == "oneOf");

    json_schema::NodeDescriptor double_nodes[3]{};
    double_nodes[0].oneof_offset = 0U;
    double_nodes[0].oneof_count = 2U;
    double_nodes[1].type_mask = json_schema::kTypeInteger;
    double_nodes[2].type_mask = json_schema::kTypeInteger;
    const std::uint32_t both_lists[] = {1U, 2U};
    const json_schema::SchemaDescriptor both_schema{
        double_nodes, 3U, nullptr, 0U, nullptr, 0U, both_lists, 2U,
        nullptr,      0U, nullptr, 0U, nullptr, 0U, 0U,
    };
    CHECK(!json_schema::validate_descriptor(both_schema, nlohmann::json(1), failure, false));
    CHECK(std::string_view(failure.keyword) == "oneOf");

    json_schema::NodeDescriptor bad_item{};
    bad_item.type_mask = json_schema::kTypeArray;
    bad_item.flags = json_schema::kFlagHasItems;
    bad_item.items_node = json_schema::kNoIndex;
    const json_schema::NodeDescriptor bad_nodes[] = {bad_item};
    const json_schema::SchemaDescriptor bad_schema{
        bad_nodes, 1U, nullptr, 0U, nullptr, 0U, nullptr, 0U,
        nullptr,   0U, nullptr, 0U, nullptr, 0U, 0U,
    };
    CHECK(
        !json_schema::validate_descriptor(bad_schema, nlohmann::json::array({1}), failure, false));
    CHECK(std::string_view(failure.keyword) == "schema");

    const json_schema::SchemaDescriptor empty_schema{
        nullptr, 1U, nullptr, 0U, nullptr, 0U, nullptr, 0U,
        nullptr, 0U, nullptr, 0U, nullptr, 0U, 5U,
    };
    CHECK(!json_schema::validate_descriptor(empty_schema, nlohmann::json(1), failure, false));
    CHECK(std::string_view(failure.path) == "$");
    CHECK(std::string_view(failure.keyword) == "schema");
}

void test_depth_bound_and_path_truncation() {
    json_schema::NodeDescriptor recursive{};
    recursive.flags = json_schema::kFlagHasRef;
    recursive.ref_node = 0U;
    const json_schema::NodeDescriptor recursive_nodes[] = {recursive};
    const json_schema::SchemaDescriptor recursive_schema{
        recursive_nodes, 1U, nullptr, 0U, nullptr, 0U, nullptr, 0U,
        nullptr,         0U, nullptr, 0U, nullptr, 0U, 0U,
    };
    json_schema::ValidationFailure failure{};
    CHECK(!json_schema::validate_descriptor(recursive_schema, nlohmann::json(1), failure, false));
    CHECK(std::string_view(failure.path) == "$");
    CHECK(std::string_view(failure.keyword) == "$ref");

    const std::string long_key(300U, 'a');
    const std::string_view strings[] = {std::string_view(long_key)};
    const json_schema::PropertyDescriptor properties[] = {{0U, 1U}};
    json_schema::NodeDescriptor path_nodes[3]{};
    path_nodes[0].type_mask = json_schema::kTypeObject;
    path_nodes[0].property_offset = 0U;
    path_nodes[0].property_count = 1U;
    path_nodes[1].type_mask = json_schema::kTypeArray;
    path_nodes[1].flags = json_schema::kFlagHasItems;
    path_nodes[1].items_node = 2U;
    path_nodes[2].type_mask = json_schema::kTypeInteger;
    const json_schema::SchemaDescriptor path_schema{
        path_nodes, 3U, properties, 1U, nullptr, 0U, nullptr, 0U,
        nullptr,    0U, nullptr,    0U, strings, 1U, 0U,
    };
    nlohmann::json document = nlohmann::json::object();
    document[long_key] = nlohmann::json::array({7});
    CHECK(json_schema::validate_descriptor(path_schema, document, failure, false));
}

void test_normalization_branches() {
    nlohmann::json number = 5;
    json_schema::normalize_lowercase_path(number, "");
    CHECK(number == 5);

    nlohmann::json text = "AbC";
    json_schema::normalize_lowercase_path(text, "");
    CHECK(text == "abc");

    nlohmann::json object = nlohmann::json::object();
    object["State"] = "Upper";
    json_schema::normalize_lowercase_path(object, "State");
    CHECK(object["State"] == "upper");

    nlohmann::json object_array = nlohmann::json::object();
    json_schema::normalize_lowercase_path(object_array, ".State");
    CHECK(object_array.is_object());

    nlohmann::json items = nlohmann::json::array();
    items.push_back(nlohmann::json::object({{"State", "MiXeD"}}));
    json_schema::normalize_lowercase_path(items, ".State");
    CHECK(items[0]["State"] == "mixed");

    nlohmann::json array_root = nlohmann::json::array();
    array_root.push_back(nlohmann::json::object({{"State", "Loop"}}));
    json_schema::normalize_lowercase_path(array_root, "State");
    CHECK(array_root[0]["State"] == "Loop");
}

} // namespace

int main() {
    test_literal_kinds();
    test_type_bits_and_bounds();
    test_oneof_and_invalid_nodes();
    test_depth_bound_and_path_truncation();
    test_normalization_branches();
    std::printf("json_schema_runtime: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
