// nexigen::exec instance layout and atomic JSON file I/O (change
// raise-aggregate-coverage, task 3.2): directory creation and read/write error
// branches.
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <csignal>
#include <fstream>
#include <string>
#include <sys/resource.h>
#include <system_error>
#include <thread>

#include <nlohmann/json.hpp>

#include <nexigen/exec/instance/instance_file_io.hpp>
#include <nexigen/exec/instance/instance_settings.hpp>

namespace exec = nexigen::exec;
namespace core = nexigen::core;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

[[nodiscard]] std::string temp_dir() {
    static int counter = 0;
    ++counter;
    const std::string path = "/tmp/opencode/nexigen_instance_io_" +
                             std::to_string(static_cast<long long>(::getpid())) + "_" +
                             std::to_string(counter);
    std::error_code error;
    std::filesystem::remove_all(path, error);
    std::filesystem::create_directories(path, error);
    return path;
}

void remove_tree(const std::string& path) {
    std::error_code error;
    std::filesystem::remove_all(path, error);
}

void test_instance_dirs() {
    NX_CHECK(!exec::create_instance_dir("relative/path").has_value());
    NX_CHECK(!exec::create_instance_dir("/proc/nexigen-instance/child").has_value());

    const std::string root = temp_dir();
    const std::string nested = root + "/app/instance";
    NX_CHECK(exec::create_instance_dir(nested).has_value());
    NX_CHECK(std::filesystem::is_directory(nested));

    const std::string blocker = root + "/blocker";
    {
        std::ofstream file(blocker, std::ios::binary);
        file << "x";
    }
    NX_CHECK(!exec::create_instance_dir(blocker + "/child").has_value());

    NX_CHECK(!exec::create_artifact_dir("relative/path").has_value());
    NX_CHECK(!exec::create_artifact_dir("/proc/nexigen-artifact/child").has_value());
    NX_CHECK(exec::create_artifact_dir(root + "/artifacts").has_value());
    remove_tree(root);
}

void test_json_io() {
    const std::string root = temp_dir();
    const std::string path = root + "/resource.json";
    const nlohmann::json document{{"pid", 42}, {"name", "instance"}};

    NX_CHECK(exec::write_json_file(path, document).has_value());
    const auto read_back = exec::read_json_file(path);
    NX_CHECK(read_back.has_value());
    if (read_back.has_value()) {
        NX_CHECK((*read_back)["pid"] == 42);
    }

    NX_CHECK(!exec::write_json_file(root + "/missing/resource.json", document).has_value());
    NX_CHECK(!exec::write_json_file(root, document).has_value());

    NX_CHECK(!exec::read_json_file(root + "/absent.json").has_value());
    NX_CHECK(!exec::read_json_file(root).has_value());
    const std::string bad = root + "/bad.json";
    {
        std::ofstream file(bad, std::ios::binary);
        file << "{bad";
    }
    const auto invalid = exec::read_json_file(bad);
    NX_CHECK(!invalid.has_value());
    if (!invalid.has_value()) {
        NX_CHECK(invalid.error() == core::ErrorCode::InvalidArgument);
    }
    remove_tree(root);
}

/// A write that exceeds RLIMIT_FSIZE fails after open/truncate; ignoring
/// SIGXFSZ turns the kernel kill into an EFBIG error return (task 3.2).
void test_write_failure() {
    const std::string root = temp_dir();
    const std::string path = root + "/large.json";

    struct rlimit original{};
    NX_CHECK(::getrlimit(RLIMIT_FSIZE, &original) == 0);
    const auto previous_handler = ::signal(SIGXFSZ, SIG_IGN);
    // Lower only the soft limit: the hard limit is irreversible for non-root
    // processes and must stay restorable.
    struct rlimit tiny{1, original.rlim_max};
    NX_CHECK(::setrlimit(RLIMIT_FSIZE, &tiny) == 0);

    const nlohmann::json document{{"blob", std::string(64, 'x')}};
    const core::Status status = exec::write_json_file(path, document);

    NX_CHECK(::setrlimit(RLIMIT_FSIZE, &original) == 0);
    ::signal(SIGXFSZ, previous_handler);
    NX_CHECK(!status.has_value());
    remove_tree(root);
}

[[nodiscard]] bool known_metadata_document(const nlohmann::json& document,
                                           const nlohmann::json& previous,
                                           const nlohmann::json& next) {
    if (!document.is_object()) {
        return false;
    }
    if (!document.contains("state") || !document.contains("payload")) {
        return false;
    }
    if (document["state"] == "running" && document["payload"] == previous["payload"]) {
        return true;
    }
    return document["state"] == "stopped" && document["payload"] == next["payload"];
}

void read_metadata_loop(const std::string& path, const nlohmann::json& previous,
                        const nlohmann::json& next, std::atomic<bool>& ready,
                        std::atomic<bool>& stop, std::atomic<int>& failures,
                        std::atomic<int>& reads) {
    ready.store(true, std::memory_order_release);
    while (!stop.load(std::memory_order_acquire)) {
        const auto document = exec::read_json_file(path);
        if (!document) {
            failures.fetch_add(1);
            continue;
        }
        if (!known_metadata_document(*document, previous, next)) {
            failures.fetch_add(1);
        }
        reads.fetch_add(1);
    }
}

void write_metadata_loop(const std::string& path, const nlohmann::json& previous,
                         const nlohmann::json& next, std::atomic<int>& failures) {
    for (int i = 0; i < 200; ++i) {
        const core::Status wrote = exec::write_json_file(path, (i % 2) == 0 ? next : previous);
        if (!wrote.has_value()) {
            failures.fetch_add(1);
        }
    }
}

void test_atomic_metadata_visibility() {
    const std::string root = temp_dir();
    const std::string path = root + "/suite-state.json";
    const nlohmann::json previous{{"state", "running"}, {"payload", std::string(2048, 'a')}};
    const nlohmann::json next{{"state", "stopped"}, {"payload", std::string(2048, 'b')}};
    NX_CHECK(exec::write_json_file(path, previous).has_value());

    std::atomic<bool> ready{false};
    std::atomic<bool> stop{false};
    std::atomic<int> failures{0};
    std::atomic<int> reads{0};
    std::thread reader(
        [&] { read_metadata_loop(path, previous, next, ready, stop, failures, reads); });
    while (!ready.load(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    write_metadata_loop(path, previous, next, failures);
    stop.store(true, std::memory_order_release);
    reader.join();
    // @scenario exec/app-suite#Metadata writes are atomic
    NX_CHECK(failures.load() == 0);
    NX_CHECK(reads.load() > 0);
    const auto final_document = exec::read_json_file(path);
    NX_CHECK(final_document.has_value());
    if (final_document) {
        const std::string state = (*final_document)["state"].get<std::string>();
        NX_CHECK(state == "running" || state == "stopped");
    }
    remove_tree(root);
}

} // namespace

int main() {
    test_instance_dirs();
    test_json_io();
    test_write_failure();
    test_atomic_metadata_visibility();
    std::printf("instance_io: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
