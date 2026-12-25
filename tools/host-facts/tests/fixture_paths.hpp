// Shared host-fact fixture corpus path helper (change host-facts-layer).
#pragma once

#include <filesystem>
#include <string_view>

#ifndef NEXIGEN_HOST_FACTS_FIXTURE_DIR
#error "NEXIGEN_HOST_FACTS_FIXTURE_DIR must point at tools/host-facts/tests/fixtures"
#endif

namespace nexigen::tools::host::test_support {

[[nodiscard]] inline std::filesystem::path fixture_root() {
    return std::filesystem::path(NEXIGEN_HOST_FACTS_FIXTURE_DIR);
}

[[nodiscard]] inline std::filesystem::path fixture_dir(std::string_view name) {
    return fixture_root() / std::filesystem::path(name);
}

inline void copy_fixture_into(std::string_view name, const std::filesystem::path& destination) {
    const std::filesystem::path source = fixture_dir(name);
    std::filesystem::create_directories(destination);
    if (!std::filesystem::exists(source)) {
        return;
    }
    for (const auto& entry : std::filesystem::recursive_directory_iterator(source)) {
        const std::filesystem::path relative = std::filesystem::relative(entry.path(), source);
        const std::filesystem::path target = destination / relative;
        if (entry.is_directory()) {
            std::filesystem::create_directories(target);
        } else if (entry.is_regular_file()) {
            std::filesystem::create_directories(target.parent_path());
            std::filesystem::copy_file(entry.path(), target,
                                       std::filesystem::copy_options::overwrite_existing);
        }
    }
}

} // namespace nexigen::tools::host::test_support
