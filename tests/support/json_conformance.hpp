// Shared test support for generated JSON schema conformance checks (ADR 0109).
#pragma once

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/tools/contracts/json_schema_validator.hpp>

#ifndef NEXIGEN_SCHEMA_EXAMPLE_DIR
#error "NEXIGEN_SCHEMA_EXAMPLE_DIR must point at schemas/examples"
#endif

namespace nexigen::test_support {

namespace contracts = nexigen::tools::contracts;

inline nlohmann::json load_json_file(const std::filesystem::path& path) {
    std::ifstream input(path);
    return nlohmann::json::parse(input, nullptr, false);
}

inline nlohmann::json load_schema_example_json(std::string_view relative) {
    return load_json_file(std::filesystem::path(NEXIGEN_SCHEMA_EXAMPLE_DIR) /
                          std::string(relative));
}

inline std::vector<std::string> schema_example_names(std::string_view schema_id,
                                                     std::string_view kind) {
    std::vector<std::string> names;
    const std::filesystem::path directory = std::filesystem::path(NEXIGEN_SCHEMA_EXAMPLE_DIR) /
                                            std::string(schema_id) / std::string(kind);
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error)) {
        return names;
    }
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") {
            continue;
        }
        const std::string filename = entry.path().filename().string();
        if (filename.ends_with(".expect.json")) {
            continue;
        }
        names.push_back(filename);
    }
    std::sort(names.begin(), names.end());
    return names;
}

inline std::string conformance_failure(std::string_view schema_id, std::string_view source,
                                       const nlohmann::json& document) {
    const contracts::ValidationResult result = contracts::validate_json(schema_id, document);
    if (result.ok) {
        return {};
    }
    return contracts::format_failure(schema_id, source, result);
}

inline bool conformance_valid(std::string_view schema_id, std::string_view source,
                              const nlohmann::json& document, int& checks, int& failures) {
    ++checks;
    const std::string failure = conformance_failure(schema_id, source, document);
    if (failure.empty()) {
        return true;
    }
    ++failures;
    std::fprintf(stderr, "%s\n", failure.c_str());
    return false;
}

} // namespace nexigen::test_support
