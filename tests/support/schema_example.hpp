// Shared schema golden-shape test support (change json-schema-contracts).
#pragma once

#include <fstream>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#ifndef NEXIGEN_SCHEMA_EXAMPLE_DIR
#error "NEXIGEN_SCHEMA_EXAMPLE_DIR must point at schemas/examples"
#endif

namespace nexigen::test_support {

inline int json_shape_kind(const nlohmann::json& value) {
    if (value.is_object()) return 0;
    if (value.is_array()) return 1;
    if (value.is_string()) return 2;
    if (value.is_boolean()) return 3;
    if (value.is_number()) return 4;
    return 5;
}

inline bool schema_shape_matches(const nlohmann::json& actual, const nlohmann::json& expected) {
    if (expected.is_object()) {
        if (!actual.is_object()) return false;
        for (const auto& [key, value] : expected.items()) {
            if (!actual.contains(key) || !schema_shape_matches(actual[key], value)) return false;
        }
        return true;
    }
    if (expected.is_array()) {
        return actual.is_array() && (expected.empty() || actual.empty() ||
                                     schema_shape_matches(actual.front(), expected.front()));
    }
    if (actual.is_null() || expected.is_null()) return true;
    if (expected.is_number()) return actual.is_number();
    return json_shape_kind(actual) == json_shape_kind(expected);
}

inline nlohmann::json load_schema_example(std::string_view relative) {
    std::ifstream input(std::string(NEXIGEN_SCHEMA_EXAMPLE_DIR) + "/" + std::string(relative));
    return nlohmann::json::parse(input, nullptr, false);
}

} // namespace nexigen::test_support
