// nexigen::hub — run-root discovery and inotify reconciliation
// (change nexigen-hub; spec hub/discovery).
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits.h>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <dirent.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/hub/discovery.hpp>
#include <nexigen/hub/hub_tree.hpp>
#include <nexigen/exec/instance/app_spec.hpp>
#include <nexigen/exec/process/child_process.hpp>
#include <nexigen/exec/suite/suite_app_metadata.hpp>
#include <nexigen/exec/suite/suite_app_status.hpp>
#include <nexigen/exec/suite/suite_exit.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>
#include <nexigen/exec/suite/suite_metadata.hpp>
#include <nexigen/exec/suite/suite_status.hpp>
#include <nexigen/exec/suite/suite_status_app.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>
#include <nexigen/exec/process/exit_metadata.hpp>
#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>
#include <nexigen/exec/resource/resource_metadata.hpp>

namespace nexigen::hub {

namespace {

constexpr std::uint32_t watch_mask = IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO |
                                     IN_MODIFY | IN_CLOSE_WRITE | IN_MOVE_SELF | IN_DELETE_SELF;

[[nodiscard]] std::string join(std::string_view left, std::string_view right) {
    return std::string(left) + "/" + std::string(right);
}

[[nodiscard]] bool is_directory(std::string_view path) noexcept {
    struct stat status{};
    return ::stat(std::string(path).c_str(), &status) == 0 && S_ISDIR(status.st_mode);
}

[[nodiscard]] bool is_regular(std::string_view path) noexcept {
    struct stat status{};
    return ::stat(std::string(path).c_str(), &status) == 0 && S_ISREG(status.st_mode);
}

[[nodiscard]] std::vector<std::string> list_directory(std::string_view path) {
    std::vector<std::string> names;
    DIR* directory = ::opendir(std::string(path).c_str());
    if (directory == nullptr) {
        return names;
    }
    while (const dirent* entry = ::readdir(directory)) {
        const std::string_view name{entry->d_name};
        if (name == "." || name == "..") {
            continue;
        }
        names.emplace_back(name);
    }
    static_cast<void>(::closedir(directory));
    std::sort(names.begin(), names.end());
    return names;
}

[[nodiscard]] std::string canonical_path(std::string_view path) {
    char buffer[PATH_MAX]{};
    if (::realpath(std::string(path).c_str(), buffer) == nullptr) {
        return {};
    }
    return std::string(buffer);
}

[[nodiscard]] bool starts_with(std::string_view text, std::string_view prefix) noexcept {
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

/// Containment predicate for suite-metadata read targets (spec
/// hub/discovery "Suite-metadata read targets are run-root contained", design
/// D3): the candidate's real path — resolved with realpath, so symlink hops
/// count — must lie strictly inside the canonical run root. A missing or
/// unresolvable path is never contained and must not be opened; not even the
/// run root itself counts as a read target (nothing below it). The slash
/// boundary prevents a sibling directory (`/run-1` vs `/run-10`) from
/// matching as a prefix.
[[nodiscard]] bool contained(const std::string& root, std::string_view path) noexcept {
    if (root.empty() || path.empty()) {
        return false;
    }
    const std::string resolved = canonical_path(path);
    if (resolved.empty()) {
        return false;
    }
    return starts_with(resolved, root) && resolved.size() > root.size() &&
           resolved[root.size()] == '/';
}

[[nodiscard]] std::uint32_t attempt_number(std::string_view name) noexcept {
    if (!starts_with(name, "attempt-") || name.size() <= 8) {
        return 0;
    }
    std::uint32_t value = 0;
    for (std::size_t index = 8; index < name.size(); ++index) {
        const char c = name[index];
        if (c < '0' || c > '9') {
            return 0;
        }
        value = value * 10U + static_cast<std::uint32_t>(c - '0');
    }
    return value;
}

[[nodiscard]] std::string stream_id(std::string_view run_key, std::string_view suite_id,
                                    std::string_view app, std::string_view instance,
                                    std::uint32_t attempt, StreamKind kind) {
    return std::string(run_key) + ":" + std::string(suite_id) + ":" + std::string(app) + ":" +
           std::string(instance) + ":" + std::to_string(attempt) + ":" +
           std::string(to_string(kind));
}

[[nodiscard]] nexigen::contracts::AppState
combine_app_state(const std::vector<nexigen::contracts::AppState>& states) noexcept {
    bool running = false;
    bool restarting = false;
    bool failed = false;
    bool stopped = false;
    bool exited = false;
    for (const nexigen::contracts::AppState state : states) {
        if (state == nexigen::contracts::AppState::Failed) {
            failed = true;
        } else if (state == nexigen::contracts::AppState::Restarting) {
            restarting = true;
        } else if (state == nexigen::contracts::AppState::Running) {
            running = true;
        } else if (state == nexigen::contracts::AppState::Stopped) {
            stopped = true;
        } else if (state == nexigen::contracts::AppState::Exited) {
            exited = true;
        }
    }
    if (failed) {
        return nexigen::contracts::AppState::Failed;
    }
    if (restarting) {
        return nexigen::contracts::AppState::Restarting;
    }
    if (running) {
        return nexigen::contracts::AppState::Running;
    }
    if (stopped) {
        return nexigen::contracts::AppState::Stopped;
    }
    if (exited) {
        return nexigen::contracts::AppState::Exited;
    }
    return nexigen::contracts::AppState::Unknown;
}

[[nodiscard]] nexigen::contracts::AppState instance_state(const std::string& instance_dir) {
    // Read-only derivation from the on-disk instance contract: a resource.json
    // without exit.json means the instance is (or was) running; exit.json
    // attributes the end. The hub never probes /proc or signals the execution_manager.
    const core::Result<nlohmann::json> resource_document =
        exec::read_json_file(exec::instance_file_path(instance_dir, "resource.json"));
    if (!resource_document) {
        return nexigen::contracts::AppState::Unknown;
    }
    exec::ResourceMetadata resource{};
    exec::from_json(*resource_document, resource);
    if (resource.pid <= 0) {
        return nexigen::contracts::AppState::Unknown;
    }
    const core::Result<nlohmann::json> exit_document =
        exec::read_json_file(exec::instance_file_path(instance_dir, "exit.json"));
    if (!exit_document) {
        return nexigen::contracts::AppState::Running;
    }
    exec::ExitMetadata exit{};
    exec::from_json(*exit_document, exit);
    return exit.terminated_by == exec::TerminatedBy::ExecutionManager
               ? nexigen::contracts::AppState::Stopped
               : nexigen::contracts::AppState::Exited;
}

void append_attempt_streams(HubAttempt& attempt, std::string_view run_key,
                            std::string_view suite_id, std::string_view app,
                            std::string_view instance) {
    struct Entry {
        const char* name;
        StreamKind kind;
    };
    static constexpr Entry entries[] = {
        {"app.jsonl", StreamKind::App},       {"metrics.jsonl", StreamKind::Metrics},
        {"traces.jsonl", StreamKind::Traces}, {"chrono.jsonl", StreamKind::Chrono},
        {"stdout.log", StreamKind::Stdout},   {"stderr.log", StreamKind::Stderr},
    };
    attempt.streams.reserve(6);
    for (const Entry& entry : entries) {
        HubStream stream{};
        stream.id = stream_id(run_key, suite_id, app, instance, attempt.attempt, entry.kind);
        stream.kind = entry.kind;
        stream.path = join(attempt.artifact_dir, entry.name);
        attempt.streams.push_back(std::move(stream));
    }
}

} // namespace

std::string RunRoot::to_string() const {
    return "RunRoot(key=" + key + ", path=" + path + ")";
}

Discovery::~Discovery() {
    if (inotify_fd_ >= 0) {
        static_cast<void>(::close(inotify_fd_));
    }
}

core::Status Discovery::initialize(std::span<const std::string> run_dirs) noexcept {
    if (run_dirs.empty()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    roots_.clear();
    for (const std::string& supplied : run_dirs) {
        const std::string canonical = canonical_path(supplied);
        if (canonical.empty() || !is_directory(canonical)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (std::any_of(roots_.begin(), roots_.end(),
                        [&](const RunRoot& root) { return root.path == canonical; })) {
            continue;
        }
        roots_.push_back(RunRoot{"run-" + std::to_string(roots_.size() + 1), canonical});
    }
    std::sort(roots_.begin(), roots_.end(),
              [](const RunRoot& left, const RunRoot& right) { return left.path < right.path; });
    for (std::size_t index = 0; index < roots_.size(); ++index) {
        roots_[index].key = "run-" + std::to_string(index + 1);
    }

    inotify_fd_ = ::inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (inotify_fd_ < 0) {
        return std::unexpected(core::ErrorCode::SystemError);
    }
    tree_ = HubTree{};
    tree_signature_.clear();
    revision_ = 0;
    const core::Status scanned = rescan();
    if (!scanned) {
        return scanned;
    }
    return {};
}

core::Status Discovery::rescan() noexcept {
    HubTree next{};
    bool failed = false;
    for (const RunRoot& root : roots_) {
        if (!is_directory(root.path)) {
            failed = true;
            continue;
        }
        HubRun run{};
        if (scan_run(root, run)) {
            next.runs.push_back(std::move(run));
        }
    }
    nlohmann::json document;
    to_json(document, next);
    std::string signature = document.dump();
    if (signature != tree_signature_) {
        tree_ = std::move(next);
        tree_signature_ = std::move(signature);
        ++revision_;
        rebuild_watches();
    }
    return failed ? core::Status{std::unexpected(core::ErrorCode::SystemError)} : core::Status{};
}

void Discovery::handle_inotify() noexcept {
    if (inotify_fd_ < 0) {
        return;
    }
    alignas(inotify_event) char buffer[64 * 1024];
    for (;;) {
        const ssize_t count = ::read(inotify_fd_, buffer, sizeof(buffer));
        if (count <= 0) {
            if (count < 0 && errno == EINTR) {
                continue;
            }
            break;
        }
        std::size_t offset = 0;
        while (offset < static_cast<std::size_t>(count)) {
            const auto* event = reinterpret_cast<const inotify_event*>(buffer + offset);
            if ((event->mask & IN_Q_OVERFLOW) != 0U || (event->mask & IN_IGNORED) != 0U) {
                dirty_ = true;
            }
            if ((event->mask & (IN_CREATE | IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO | IN_MODIFY |
                                IN_CLOSE_WRITE | IN_MOVE_SELF | IN_DELETE_SELF)) != 0U) {
                dirty_ = true;
            }
            offset += sizeof(inotify_event) + event->len;
        }
    }
}

void Discovery::add_watch(std::string_view path) noexcept {
    if (inotify_fd_ < 0 || path.empty() || !is_directory(path)) {
        return;
    }
    const std::string name(path);
    const int descriptor = ::inotify_add_watch(inotify_fd_, name.c_str(), watch_mask);
    static_cast<void>(descriptor);
}

void Discovery::rebuild_watches() noexcept {
    if (inotify_fd_ < 0) {
        return;
    }
    for (const RunRoot& root : roots_) {
        add_watch(root.path);
        add_watch(join(root.path, ".suite"));
    }
    for (const HubRun& run : tree_.runs) {
        for (const HubSuite& suite : run.suites) {
            add_watch(suite.suite_dir);
            if (!suite.artifacts_path.empty()) {
                add_watch(suite.artifacts_path);
            }
            for (const HubApp& app : suite.apps) {
                for (const HubInstance& instance : app.instances) {
                    add_watch(instance.instance_dir);
                    for (const HubAttempt& attempt : instance.attempts) {
                        add_watch(attempt.artifact_dir);
                    }
                }
            }
        }
        for (const HubInstance& instance : run.standalone_instances) {
            add_watch(instance.instance_dir);
            for (const HubAttempt& attempt : instance.attempts) {
                add_watch(attempt.artifact_dir);
            }
        }
    }
}

bool Discovery::scan_run(const RunRoot& root, HubRun& out) noexcept {
    out.run_key = root.key;
    out.run_dir = root.path;

    const std::string suite_root = join(root.path, ".suite");
    for (const std::string& name : list_directory(suite_root)) {
        const std::string suite_dir = join(suite_root, name);
        if (!is_directory(suite_dir) || !is_regular(join(suite_dir, "suite.json"))) {
            continue;
        }
        HubSuite suite{};
        scan_suite(root, suite_dir, suite);
        if (!suite.suite_id.empty()) {
            out.suites.push_back(std::move(suite));
        }
    }
    scan_standalone(root, out);
    return true;
}

namespace {

/// Read and validate `suite.json`; false when absent/unreadable or empty id.
[[nodiscard]] bool load_suite_document(const std::string& suite_dir,
                                       exec::SuiteMetadata& metadata) {
    const core::Result<nlohmann::json> document =
        exec::read_json_file(join(suite_dir, "suite.json"));
    if (!document) {
        return false;
    }
    exec::from_json(*document, metadata);
    return !metadata.suite_id.empty();
}

/// Fill identity and the contained execution_manager-log stream.
///
/// Spec hub/discovery "Suite-metadata read targets are run-root contained"
/// (design D3): every path that originates in suite.json is proven contained
/// at tree-build time before it is stored or derived from; uncontained sources
/// leave the stored path empty, produce no streams, and degrade gracefully
/// ("Non-contained suite metadata degrades gracefully"). The execution_manager log is
/// derived from the already-contained artifacts path, so its own containment
/// check covers hostile `suite_id` content too.
void apply_suite_streams(const RunRoot& root, const std::string& suite_dir,
                         const exec::SuiteMetadata& metadata, HubSuite& out) {
    out.suite_id = metadata.suite_id;
    out.suite_dir = suite_dir;
    if (!contained(root.path, metadata.artifacts_path)) {
        return;
    }
    out.artifacts_path = metadata.artifacts_path;
    const std::string execution_manager_log_path =
        join(join(out.artifacts_path, out.suite_id), "execution_manager.jsonl");
    if (contained(root.path, execution_manager_log_path)) {
        out.execution_manager_log.id = stream_id(
            root.key, out.suite_id, "suite", "execution_manager", 0, StreamKind::ExecutionManager);
        out.execution_manager_log.kind = StreamKind::ExecutionManager;
        out.execution_manager_log.path = execution_manager_log_path;
    }
}

/// Apply suite-state then suite-exit precedence; returns whether state existed.
[[nodiscard]] bool apply_suite_outcome(const std::string& suite_dir, HubSuite& out,
                                       exec::SuiteStatus& status) {
    exec::SuiteState recorded_state = exec::SuiteState::Unknown;
    bool have_status = false;
    if (const core::Result<nlohmann::json> state_document =
            exec::read_json_file(join(suite_dir, "suite-state.json"))) {
        exec::from_json(*state_document, status);
        have_status = true;
        recorded_state = status.state;
        out.suite_restarts_used = status.suite_restarts_used;
    }
    if (const core::Result<nlohmann::json> exit_document =
            exec::read_json_file(join(suite_dir, "suite-exit.json"))) {
        exec::SuiteExit exit{};
        exec::from_json(*exit_document, exit);
        recorded_state = exit.state;
        out.reason = exit.reason;
    }
    out.state = recorded_state;
    return have_status;
}

/// Find or append the app container; returns its index in out.apps.
[[nodiscard]] std::size_t upsert_app(HubSuite& out,
                                     std::unordered_map<std::string, std::size_t>& app_index,
                                     const std::string& app_name) {
    const auto found = app_index.find(app_name);
    if (found != app_index.end()) {
        return found->second;
    }
    const std::size_t index = out.apps.size();
    HubApp app{};
    app.app = app_name;
    out.apps.push_back(std::move(app));
    app_index.emplace(app_name, index);
    return index;
}

/// Build one instance with the contained-directory and recorded-state rules.
///
/// Design D3: a per-app `instance_dir` that resolves outside the run root is
/// rejected — nothing is stored, no resource.json/exit.json of the foreign
/// directory is read, and the instance reports unknown state (recorded
/// suite-state entries of affected instances are not applied either, per the
/// "Escaped instance directory is rejected" scenario).
[[nodiscard]] HubInstance make_suite_instance(const RunRoot& root,
                                              const exec::SuiteAppMetadata& app_meta,
                                              bool have_status, const exec::SuiteStatus& status) {
    HubInstance instance{};
    instance.instance = app_meta.instance;
    if (!contained(root.path, app_meta.instance_dir)) {
        return instance;
    }
    instance.instance_dir = app_meta.instance_dir;
    instance.state = instance_state(instance.instance_dir);
    if (!have_status) {
        return instance;
    }
    for (const exec::SuiteAppStatus& recorded : status.apps) {
        if (recorded.app == app_meta.app && recorded.instance == app_meta.instance) {
            instance.state = recorded.state;
            break;
        }
    }
    return instance;
}

/// Aggregate each app's instances into its app-level state.
void derive_app_states(HubSuite& out) {
    for (HubApp& app : out.apps) {
        std::vector<nexigen::contracts::AppState> states;
        states.reserve(app.instances.size());
        for (const HubInstance& instance : app.instances) {
            states.push_back(instance.state);
        }
        app.state = combine_app_state(states);
    }
}

/// When no recorded suite outcome exists, derive it from the app states.
void derive_unknown_suite_state(HubSuite& out) {
    if (out.state != exec::SuiteState::Unknown) {
        return;
    }
    std::vector<nexigen::contracts::AppState> states;
    states.reserve(out.apps.size());
    for (const HubApp& app : out.apps) {
        states.push_back(app.state);
    }
    const nexigen::contracts::AppState combined = combine_app_state(states);
    if (combined == nexigen::contracts::AppState::Running ||
        combined == nexigen::contracts::AppState::Restarting) {
        out.state = exec::SuiteState::Running;
    } else if (combined == nexigen::contracts::AppState::Failed) {
        out.state = exec::SuiteState::Failed;
    }
}

} // namespace

void Discovery::scan_suite(const RunRoot& root, const std::string& suite_dir,
                           HubSuite& out) noexcept {
    exec::SuiteMetadata metadata{};
    if (!load_suite_document(suite_dir, metadata)) {
        return;
    }
    apply_suite_streams(root, suite_dir, metadata, out);

    exec::SuiteStatus status{};
    const bool have_status = apply_suite_outcome(suite_dir, out, status);

    std::unordered_map<std::string, std::size_t> app_index{};
    for (const exec::SuiteAppMetadata& app_meta : metadata.apps) {
        const std::size_t index = upsert_app(out, app_index, app_meta.app);
        HubInstance instance = make_suite_instance(root, app_meta, have_status, status);
        scan_attempts(root, metadata.artifacts_path, metadata.suite_id, app_meta.app,
                      app_meta.instance, root.key, instance);
        out.apps[index].instances.push_back(std::move(instance));
    }

    derive_app_states(out);
    derive_unknown_suite_state(out);
}

void Discovery::scan_attempts(const RunRoot& root, std::string_view artifacts_path,
                              std::string_view suite_id, std::string_view app,
                              std::string_view instance, std::string_view run_key,
                              HubInstance& out) noexcept {
    if (artifacts_path.empty()) {
        return;
    }
    const std::string base = join(join(join(artifacts_path, suite_id), app), instance);
    // Design D3: `app`/`instance` are suite.json content as well, so the
    // composed base may still escape the run root; containment is proven
    // before the directory is listed (and a missing base — no attempts yet —
    // is not contained, which matches the tolerant no-streams behavior).
    if (!contained(root.path, base)) {
        return;
    }
    for (const std::string& name : list_directory(base)) {
        const std::uint32_t attempt = attempt_number(name);
        if (attempt == 0U) {
            continue;
        }
        HubAttempt entry{};
        entry.attempt = attempt;
        entry.artifact_dir = join(base, name);
        append_attempt_streams(entry, run_key, suite_id, app, instance);
        out.attempts.push_back(std::move(entry));
    }
    std::sort(out.attempts.begin(), out.attempts.end(),
              [](const HubAttempt& left, const HubAttempt& right) {
                  return left.attempt < right.attempt;
              });
}

void Discovery::scan_standalone(const RunRoot& root, HubRun& out) noexcept {
    const std::vector<std::string> names = list_directory(root.path);
    out.standalone_instances.reserve(names.size());
    for (const std::string& name : names) {
        if (name == ".suite") {
            continue;
        }
        const std::string candidate = join(root.path, name);
        if (!is_directory(candidate) || !is_regular(join(candidate, "resource.json"))) {
            continue;
        }
        HubInstance instance{};
        instance.instance = "1";
        instance.instance_dir = candidate;
        instance.state = instance_state(candidate);
        HubAttempt attempt{};
        attempt.attempt = 1;
        attempt.artifact_dir = candidate;
        append_attempt_streams(attempt, root.key, "standalone", name, "1");
        instance.attempts.push_back(std::move(attempt));
        out.standalone_instances.push_back(std::move(instance));
    }
}

} // namespace nexigen::hub
