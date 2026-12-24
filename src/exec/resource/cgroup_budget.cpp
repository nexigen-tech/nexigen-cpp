// nexigen::exec — run-scoped cgroup v2 accounting and group budgets.
#include <nexigen/exec/resource/cgroup_budget.hpp>

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

namespace nexigen::exec {

namespace {

constexpr std::uint64_t k_bytes_per_mib = 1024ULL * 1024ULL;

std::atomic<std::uint64_t> g_accounting_failures{0};
std::atomic<std::uint64_t> g_cleanup_failures{0};

[[nodiscard]] bool has_parent_segment(std::string_view segment) noexcept {
    if (segment.empty() || segment.size() > 128U || segment == "." || segment == "..") {
        return false;
    }
    for (const char c : segment) {
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '.' || c == '_' || c == '-')) {
            return false;
        }
    }
    return segment.find("..") == std::string_view::npos;
}

[[nodiscard]] core::Status write_control(const std::filesystem::path& path,
                                         const std::string& value) noexcept {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    out << value;
    if (!out.good()) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    return {};
}

/// @brief Remove one directory entry or record its child directory for later removal.
///
/// cgroupfs control files cannot be unlinked; their unlink failures are ignored
/// because the parent directory removal reclaims them.
/// @param directory Parent directory being emptied.
/// @param name Entry name.
/// @param subdirectories Child directories collected for deepest-first removal.
/// @param error_out Last errno on failure.
/// @return `true` when the entry was removed or queued.
[[nodiscard]] bool handle_removal_entry(const std::filesystem::path& directory, const char* name,
                                        std::vector<std::string>& subdirectories,
                                        int& error_out) noexcept {
    const std::filesystem::path child = directory / name;
    struct stat info{};
    if (::lstat(child.c_str(), &info) != 0) {
        if (errno == ENOENT) {
            return true;
        }
        error_out = errno;
        return false;
    }
    if (S_ISDIR(info.st_mode)) {
        subdirectories.emplace_back(name);
        return true;
    }
    if (::unlink(child.c_str()) != 0 && errno != ENOENT) {
        // cgroupfs control files vanish with the directory; ignore unlink.
    }
    return true;
}

/// @brief Remove one directory tree deepest-first without unlinking cgroupfs pseudo-files.
///
/// @param directory Directory to remove.
/// @param error_out Last errno when removal fails.
/// @return `true` when the directory and every descendant were removed.
[[nodiscard]] bool remove_directory_deepest_first(const std::filesystem::path& directory,
                                                  int& error_out) noexcept {
    DIR* const dir = ::opendir(directory.c_str());
    if (dir == nullptr) {
        if (errno == ENOENT) {
            return true;
        }
        error_out = errno;
        return false;
    }
    bool ok = true;
    std::vector<std::string> subdirectories;
    while (const dirent* const entry = ::readdir(dir)) {
        const char* const name = entry->d_name;
        if (std::string_view(name) == "." || std::string_view(name) == "..") {
            continue;
        }
        if (!handle_removal_entry(directory, name, subdirectories, error_out)) {
            ok = false;
        }
    }
    static_cast<void>(::closedir(dir));
    for (const std::string& subdirectory : subdirectories) {
        if (!remove_directory_deepest_first(directory / subdirectory, error_out)) {
            ok = false;
        }
    }
    if (!ok) {
        return false;
    }
    if (::rmdir(directory.c_str()) != 0) {
        if (errno == ENOENT) {
            return true;
        }
        error_out = errno;
        return false;
    }
    return true;
}

void report_accounting_degraded(std::string_view detail) noexcept {
    record_cgroup_accounting_failure();
    std::fprintf(stderr, "nexigen-exec: event=cgroup_accounting_degraded detail=%.*s\n",
                 static_cast<int>(detail.size()), detail.data());
}

[[nodiscard]] bool enable_ancestor_controllers(const std::filesystem::path& directory,
                                               bool required) noexcept {
    const std::filesystem::path control = directory / "cgroup.subtree_control";
    std::error_code error;
    if (!std::filesystem::exists(control, error)) {
        return true;
    }
    if (write_control(control, "+cpu +memory +io").has_value()) {
        return true;
    }
    if (!required) {
        report_accounting_degraded("subtree_control");
        return true;
    }
    return false;
}

[[nodiscard]] core::Status ensure_directory(const std::filesystem::path& directory, bool required,
                                            std::string_view detail) noexcept {
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (!error) {
        return {};
    }
    if (required) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    report_accounting_degraded(detail);
    return {};
}

[[nodiscard]] core::Status enable_path_controllers(const std::filesystem::path& root,
                                                   const std::filesystem::path& leaf,
                                                   bool required) noexcept {
    std::vector<std::filesystem::path> ancestors;
    std::filesystem::path cursor = root;
    ancestors.push_back(cursor);
    const auto relative = leaf.lexically_relative(root);
    for (const auto& component : relative) {
        if (component == "." || component.empty()) {
            continue;
        }
        cursor /= component;
        ancestors.push_back(cursor);
    }
    for (const auto& ancestor : ancestors) {
        if (!enable_ancestor_controllers(ancestor, required)) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
    }
    return {};
}

[[nodiscard]] const ResourceGroupConfig* find_group(const SuiteManifest& manifest,
                                                    std::string_view name) noexcept {
    if (name.empty()) {
        return nullptr;
    }
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (group.name == name) {
            return &group;
        }
    }
    return nullptr;
}

[[nodiscard]] core::Status prepare_budget_groups(const SuiteManifest& manifest,
                                                 const std::filesystem::path& root) noexcept {
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (!group_has_cgroup_budget(group)) {
            continue;
        }
        const std::string path_text = resource_group_cgroup_path(manifest, group);
        if (path_text.empty()) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        const std::filesystem::path directory(path_text);
        std::error_code error;
        std::filesystem::create_directories(directory, error);
        if (error) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        if (!enable_path_controllers(root, directory, true).has_value()) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
        if (group.cpu_quota_us > 0U) {
            const std::string cpu_max =
                std::to_string(group.cpu_quota_us) + " " + std::to_string(group.cpu_period_us);
            if (const core::Status written = write_control(directory / "cpu.max", cpu_max);
                !written) {
                return written;
            }
        }
        if (group.memory_max_mb > 0U) {
            const std::string memory_max = std::to_string(group.memory_max_mb * k_bytes_per_mib);
            if (const core::Status written = write_control(directory / "memory.max", memory_max);
                !written) {
                return written;
            }
        }
    }
    return {};
}

[[nodiscard]] core::Status prepare_app_leaf(const SuiteManifest& manifest, const AppSpec& spec,
                                            const std::filesystem::path& root) noexcept {
    const std::string leaf_text = application_cgroup_path(manifest, spec);
    if (leaf_text.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const ResourceGroupConfig* group = find_group(manifest, spec.resource_group);
    const bool budgeted = group != nullptr && group_has_cgroup_budget(*group);
    const std::filesystem::path leaf(leaf_text);
    if (const core::Status created = ensure_directory(leaf, budgeted, "leaf_create_failed");
        !created) {
        return created;
    }
    if (budgeted) {
        if (!enable_path_controllers(root, leaf.parent_path(), true).has_value()) {
            return std::unexpected(core::ErrorCode::SystemError);
        }
    } else {
        std::error_code error;
        if (!enable_path_controllers(root, leaf.parent_path(), false).has_value()) {
            report_accounting_degraded("subtree_control");
        }
    }
    return {};
}

} // namespace

bool valid_cgroup_segment(std::string_view segment) noexcept {
    return has_parent_segment(segment);
}

core::Status validate_cgroup_paths(const SuiteManifest& manifest) noexcept {
    if (!valid_cgroup_segment(manifest.run_id) || !valid_cgroup_segment(manifest.suite_id)) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (!valid_cgroup_segment(group.name)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    for (const AppSpec& app : manifest.apps) {
        if (!valid_cgroup_segment(app.app) || !valid_cgroup_segment(app.instance)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (!app.resource_group.empty() && !valid_cgroup_segment(app.resource_group)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    return {};
}

std::string cgroup_slice_path(const SuiteManifest& manifest) {
    if (!valid_cgroup_segment(manifest.run_id) || !valid_cgroup_segment(manifest.suite_id)) {
        return {};
    }
    std::filesystem::path path(cgroup_root_of(manifest));
    path /= "nexigen";
    path /= manifest.run_id;
    path /= manifest.suite_id;
    return path.string();
}

std::string resource_group_cgroup_path(const SuiteManifest& manifest,
                                       const ResourceGroupConfig& group) {
    if (!valid_cgroup_segment(group.name)) {
        return {};
    }
    const std::string slice = cgroup_slice_path(manifest);
    if (slice.empty()) {
        return {};
    }
    std::filesystem::path path(slice);
    path /= "groups";
    path /= group.name;
    return path.string();
}

std::string application_cgroup_path(const SuiteManifest& manifest, std::string_view app,
                                    std::string_view instance, std::string_view resource_group) {
    if (!valid_cgroup_segment(app) || !valid_cgroup_segment(instance) ||
        (!resource_group.empty() && !valid_cgroup_segment(resource_group))) {
        return {};
    }
    const std::string slice = cgroup_slice_path(manifest);
    if (slice.empty()) {
        return {};
    }
    std::filesystem::path path(slice);
    if (!resource_group.empty()) {
        path /= "groups";
        path /= resource_group;
        path /= "apps";
    } else {
        path /= "apps";
    }
    path /= app;
    path /= instance;
    return path.string();
}

std::string application_cgroup_path(const SuiteManifest& manifest, const AppSpec& spec) {
    return application_cgroup_path(manifest, spec.app, spec.instance, spec.resource_group);
}

[[nodiscard]] core::Status prepare_resource_groups_impl(const SuiteManifest& manifest) noexcept {
    if (const core::Status valid = validate_cgroup_paths(manifest); !valid) {
        return valid;
    }
    const std::filesystem::path root(cgroup_root_of(manifest));
    const std::string slice_text = cgroup_slice_path(manifest);
    const std::filesystem::path slice(slice_text);

    // Declared group budgets are fatal when they cannot be created/written.
    if (const core::Status budgets = prepare_budget_groups(manifest, root); !budgets) {
        return budgets;
    }

    // Group parent cgroups for unbudgeted groups are accounting-only.
    for (const ResourceGroupConfig& group : manifest.resource_groups) {
        if (group_has_cgroup_budget(group)) {
            continue;
        }
        const std::string text = resource_group_cgroup_path(manifest, group);
        if (text.empty()) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (const core::Status created =
                ensure_directory(std::filesystem::path(text), false, "group_create_failed");
            !created) {
            return created;
        }
    }

    // Slice itself is required for budgeted apps; best-effort otherwise.
    const bool any_budgeted = [&manifest] {
        for (const ResourceGroupConfig& group : manifest.resource_groups) {
            if (group_has_cgroup_budget(group)) {
                return true;
            }
        }
        return false;
    }();
    if (const core::Status slice_created =
            ensure_directory(slice, any_budgeted, "slice_create_failed");
        !slice_created) {
        return slice_created;
    }
    if (const core::Status controllers = enable_path_controllers(root, slice, any_budgeted);
        !controllers) {
        return controllers;
    }
    for (const AppSpec& spec : manifest.apps) {
        if (const core::Status leaf = prepare_app_leaf(manifest, spec, root); !leaf) {
            return leaf;
        }
    }
    return {};
}

core::Status prepare_resource_groups(const SuiteManifest& manifest) noexcept {
    core::Status prepared = prepare_resource_groups_impl(manifest);
    if (!prepared && prepared.error() == core::ErrorCode::SystemError) {
        static_cast<void>(cleanup_suite_cgroups(manifest));
    }
    return prepared;
}

core::Status cleanup_suite_cgroups(const SuiteManifest& manifest) noexcept {
    if (const core::Status valid = validate_cgroup_paths(manifest); !valid) {
        return valid;
    }
    const std::string slice_text = cgroup_slice_path(manifest);
    if (slice_text.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    const std::filesystem::path root(cgroup_root_of(manifest));
    const std::filesystem::path slice(slice_text);
    const std::filesystem::path normalized_root = root.lexically_normal();
    const std::filesystem::path normalized_slice = slice.lexically_normal();
    if (normalized_slice == normalized_root ||
        normalized_slice.lexically_relative(normalized_root).empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::error_code error;
    if (!std::filesystem::exists(slice, error)) {
        return {};
    }
    // Retry a few times for kernel EBUSY while a just-reaped task clears.
    for (int attempt = 0; attempt < 5; ++attempt) {
        int removal_error = 0;
        if (remove_directory_deepest_first(slice, removal_error)) {
            return {};
        }
        if (removal_error != EBUSY) {
            record_cgroup_cleanup_failure();
            std::fprintf(stderr, "nexigen-exec: event=cgroup_cleanup_failed suite=%s\n",
                         manifest.suite_id.c_str());
            return std::unexpected(core::ErrorCode::SystemError);
        }
        ::usleep(1000);
    }
    record_cgroup_cleanup_failure();
    std::fprintf(stderr, "nexigen-exec: event=cgroup_cleanup_failed suite=%s\n",
                 manifest.suite_id.c_str());
    return std::unexpected(core::ErrorCode::SystemError);
}

void record_cgroup_accounting_failure() noexcept {
    g_accounting_failures.fetch_add(1U, std::memory_order_relaxed);
}

std::uint64_t take_cgroup_accounting_failures() noexcept {
    return g_accounting_failures.exchange(0U, std::memory_order_acq_rel);
}

std::uint64_t cgroup_accounting_failures_total() noexcept {
    return g_accounting_failures.load(std::memory_order_relaxed);
}

void record_cgroup_cleanup_failure() noexcept {
    g_cleanup_failures.fetch_add(1U, std::memory_order_relaxed);
}

std::uint64_t take_cgroup_cleanup_failures() noexcept {
    return g_cleanup_failures.exchange(0U, std::memory_order_acq_rel);
}

std::uint64_t cgroup_cleanup_failures_total() noexcept {
    return g_cleanup_failures.load(std::memory_order_relaxed);
}

} // namespace nexigen::exec
