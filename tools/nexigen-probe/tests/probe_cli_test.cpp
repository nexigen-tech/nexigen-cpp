// CLI integration tests: introspection modes, filters, formats, watch, offline.
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <signal.h>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

#include <nlohmann/json.hpp>

#include "probe_test_support.hpp"
#include "nexigen/tools/probe/probe_cli.hpp"
#include "nexigen/tools/probe/probe_config_parse.hpp"
#include "nexigen/tools/probe/probe_health.hpp"
#include "nexigen/tools/probe/probe_offline.hpp"
#include "nexigen/tools/probe/probe_service.hpp"

namespace probe_test {
namespace {

namespace probe = nexigen::tools::probe;
namespace proto = nexigen::tools::probe::protocol;
using nlohmann::json;

void write_file(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

int run_cli(const std::vector<std::string>& args) {
    std::vector<const char*> argv;
    argv.reserve(args.size());
    for (const auto& arg : args)
        argv.push_back(arg.c_str());
    return probe::run_probe_cli(static_cast<int>(argv.size()), argv.data());
}

void add_resctrl_fake(FakeProbePlatform& platform) {
    platform.add_file("/sys/fs/resctrl/info/L3_MON/mon_features",
                      "llc_occupancy\nmbm_total\nmbm_local\n");
    platform.add_dir("/sys/fs/resctrl/mon_data", {"mon_L3_00"});
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/llc_occupancy", "100\n");
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/mbm_total_bytes", "200\n");
    platform.add_file("/sys/fs/resctrl/mon_data/mon_L3_00/mbm_local_bytes", "300\n");
}

void test_cli_introspection() {
    static std::atomic<int> counter{0};
    const int id = counter.fetch_add(1);
    const std::string dir = "/tmp/opencode/probe-cli-" +
                            std::to_string(static_cast<long>(::getpid())) + "-" +
                            std::to_string(id);
    const std::string socket_path = dir + "/probe.sock";
    const std::string token_path = dir + "/token";
    const std::string config_path = dir + "/config.json";
    const std::string capture_path = dir + "/should-not-exist.nxpp";
    static_cast<void>(::unlink(socket_path.c_str()));
    static_cast<void>(::rmdir(dir.c_str()));
    NX_CHECK(::mkdir(dir.c_str(), 0750) == 0);
    NX_CHECK(::chmod(dir.c_str(), 0750) == 0);
    write_file(token_path, "cli-secret-token\n");
    static_cast<void>(::unlink(capture_path.c_str()));

    FakeProbePlatform platform;
    add_resctrl_fake(platform);
    platform.add_file(token_path, "cli-secret-token\n");
    platform.euid_value = ::geteuid();
    platform.sleep_realtime = true;
    platform.egid_value = ::getegid();
    probe::ProbeConfig config{};
    config.config_version = 1;
    config.sampling_interval_ms = 100;
    config.sources[1].enabled = true;
    config.sources[1].ring_slots = 128;
    config.sources[1].ring_bytes = 65536;
    config.ipc.enabled = true;
    config.ipc.socket_path = socket_path;
    config.ipc.allowed_peer_uids = {::geteuid()};
    config.ipc.auth_token_file = token_path;
    config.ipc.max_clients = 4;
    config.ipc.max_queued_batches = 128;
    config.offline.capture_path = capture_path;
    {
        nlohmann::json document;
        to_json(document, config);
        write_file(config_path, document.dump());
    }
    NX_CHECK(probe::load_probe_config_file(config_path).has_value());
    probe::ProbeHealthRegistry health;
    health.set_lifecycle(proto::ProbeLifecycleState::Starting);
    std::atomic<bool> stop{false};
    probe::ProbeService service;
    NX_CHECK(service.initialize(config, platform, health, stop).has_value());
    NX_CHECK(service.start().has_value());
    std::this_thread::sleep_for(std::chrono::milliseconds(350));

    // @scenario tools/nexigen-probe#Metrics query lists the available catalog
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--metrics", "--source",
                      "Resctrl"}) == 0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--metrics", "--source", "Resctrl",
                      "--format", "table"}) == 0);
    // @scenario tools/nexigen-probe#Clients query reports sessions and transfer counters
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--clients"}) == 0);
    NX_CHECK(
        run_cli({"nexigen-probe", "--config", config_path, "--clients", "--format", "table"}) == 0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--status"}) == 0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--status", "--format", "table"}) ==
             0);
    // @scenario tools/nexigen-probe#Values query returns paginated cached values
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--values", "--source",
                      "Resctrl"}) == 0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--values", "--source", "Resctrl",
                      "--metric", "resctrl.llc_occupancy_bytes", "--format", "table"}) == 0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--values", "--source", "bogus"}) !=
             0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--values", "--metric",
                      "no.such.metric"}) == 0);
    // @scenario tools/nexigen-probe#Formatting and error exits stay bounded
    const std::string bad_token = dir + "/bad-token";
    write_file(bad_token, "wrong\n");
    nlohmann::json bad_doc;
    to_json(bad_doc, config);
    bad_doc["ipc"]["auth_token_file"] = bad_token;
    const std::string bad_config = dir + "/bad.json";
    write_file(bad_config, bad_doc.dump());
    NX_CHECK(run_cli({"nexigen-probe", "--config", bad_config, "--status"}) != 0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--metrics", "--format", "yaml"}) !=
             0);
    const std::string unreachable_config = dir + "/unreachable.json";
    nlohmann::json unreachable;
    to_json(unreachable, config);
    unreachable["ipc"]["socket_path"] = dir + "/missing.sock";
    write_file(unreachable_config, unreachable.dump());
    NX_CHECK(run_cli({"nexigen-probe", "--config", unreachable_config, "--status"}) != 0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", unreachable_config, "--clients"}) != 0);
    NX_CHECK(!std::ifstream(capture_path).good());

    // @scenario tools/nexigen-probe#Query modes do not start a local probe service
    const std::string inert_socket = dir + "/inert.sock";
    const std::string inert_capture = dir + "/inert-cap.nxpp";
    static_cast<void>(::unlink(inert_socket.c_str()));
    static_cast<void>(::unlink(inert_capture.c_str()));
    nlohmann::json inert;
    to_json(inert, config);
    inert["ipc"]["socket_path"] = inert_socket;
    inert["ipc"]["auth_token_file"] = token_path;
    inert["offline"]["capture_path"] = inert_capture;
    const std::string inert_config = dir + "/inert.json";
    write_file(inert_config, inert.dump());
    NX_CHECK(run_cli({"nexigen-probe", "--config", inert_config, "--status"}) != 0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", inert_config, "--watch"}) != 0);
    NX_CHECK(::access(inert_socket.c_str(), F_OK) != 0);
    NX_CHECK(::access(inert_capture.c_str(), F_OK) != 0);

    // @scenario tools/nexigen-probe#Watch streams read-only events until interrupted
    int watch_code = -1;
    std::thread watcher([&] {
        watch_code =
            run_cli({"nexigen-probe", "--config", config_path, "--watch", "--source", "Resctrl"});
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    NX_CHECK(::raise(SIGINT) == 0);
    watcher.join();
    NX_CHECK(watch_code == 0);

    service.stop_and_join();
    // Restore SIGINT default action after the watch guard cleaned up.
    static_cast<void>(::signal(SIGINT, SIG_DFL));
    static_cast<void>(::unlink(socket_path.c_str()));
    static_cast<void>(::unlink(token_path.c_str()));
    static_cast<void>(::unlink(config_path.c_str()));
    static_cast<void>(::rmdir(dir.c_str()));
}

void test_cli_offline() {
    static std::atomic<int> counter{0};
    const int id = counter.fetch_add(1);
    const std::string dir = "/tmp/opencode/probe-offline-cli-" +
                            std::to_string(static_cast<long>(::getpid())) + "-" +
                            std::to_string(id);
    const std::string target = dir + "/capture.nxpp";
    static_cast<void>(::unlink(target.c_str()));
    static_cast<void>(::rmdir(dir.c_str()));
    NX_CHECK(::mkdir(dir.c_str(), 0750) == 0);
    const std::string config_path = dir + "/config.json";
    {
        probe::ProbeConfig config{};
        config.config_version = 1;
        config.sampling_interval_ms = 100;
        config.offline.max_samples = 2;
        config.offline.max_bytes = 65536;
        nlohmann::json document;
        to_json(document, config);
        write_file(config_path, document.dump());
    }
    // @scenario tools/nexigen-probe#Offline capture is bounded and finalizes atomically
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--offline-capture", target}) == 0);
    NX_CHECK(::access(target.c_str(), F_OK) == 0);
    // Leftover temp file must not remain.
    const std::string temp = target + ".tmp." + std::to_string(static_cast<long>(::getpid()));
    NX_CHECK(::access(temp.c_str(), F_OK) != 0);
    // @scenario tools/nexigen-probe#Offline inspect validates and summarizes
    NX_CHECK(run_cli({"nexigen-probe", "--offline-inspect", target}) == 0);
    const auto summary = probe::inspect_probe_snapshot(target);
    NX_CHECK(summary.has_value());
    if (summary) {
        NX_CHECK(summary->record_count >= 1U);
        NX_CHECK((summary->flags & proto::probe_offline_flag_complete) != 0U);
    }
    // Corrupt target must be rejected with non-zero exit.
    {
        std::fstream file(target, std::ios::binary | std::ios::in | std::ios::out);
        char byte = 0;
        file.seekg(0);
        file.read(&byte, 1);
        file.seekp(0);
        byte = static_cast<char>(byte ^ 0x7F);
        file.write(&byte, 1);
    }
    NX_CHECK(run_cli({"nexigen-probe", "--offline-inspect", target}) != 0);
    NX_CHECK(run_cli({"nexigen-probe", "--offline-inspect", dir + "/missing.nxpp"}) != 0);
    const std::string missing_target = dir + "/missing/capture.nxpp";
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--offline-capture",
                      missing_target}) != 0);
    NX_CHECK(::access(missing_target.c_str(), F_OK) != 0);
    const std::string placement_config = dir + "/placement.json";
    const std::string placement_target = dir + "/placement.nxpp";
    write_file(
        placement_config,
        R"({"config_version":1,"sampling_interval_ms":100,"offline":{"max_samples":1,"max_bytes":65536},"placement":{"offline_writer":{"cpus":[1023],"apply_mode":"required"}}})");
    NX_CHECK(run_cli({"nexigen-probe", "--config", placement_config, "--offline-capture",
                      placement_target}) != 0);
    NX_CHECK(::access(placement_target.c_str(), F_OK) != 0);
    static_cast<void>(::unlink(placement_target.c_str()));

    const std::string write_error_target = dir + "/write-error.nxpp";
    {
        struct rlimit original_limit{};
        NX_CHECK(::getrlimit(RLIMIT_FSIZE, &original_limit) == 0);
        struct rlimit small_limit = original_limit;
        small_limit.rlim_cur = 80;
        NX_CHECK(::setrlimit(RLIMIT_FSIZE, &small_limit) == 0);
        auto* previous_handler = ::signal(SIGXFSZ, SIG_IGN);
        const int write_result = run_cli(
            {"nexigen-probe", "--config", config_path, "--offline-capture", write_error_target});
        static_cast<void>(::signal(SIGXFSZ, previous_handler));
        NX_CHECK(::setrlimit(RLIMIT_FSIZE, &original_limit) == 0);
        NX_CHECK(write_result != 0);
        NX_CHECK(::access(write_error_target.c_str(), F_OK) != 0);
        const std::string write_temp =
            write_error_target + ".tmp." + std::to_string(static_cast<long>(::getpid()));
        NX_CHECK(::access(write_temp.c_str(), F_OK) != 0);
    }

    static_cast<void>(::unlink(target.c_str()));
    static_cast<void>(::unlink(config_path.c_str()));
    static_cast<void>(::unlink(placement_config.c_str()));
    static_cast<void>(::rmdir(dir.c_str()));
}

void test_cli_help_validate() {
    NX_CHECK(run_cli({"nexigen-probe", "--help"}) == 0);
    NX_CHECK(run_cli({"nexigen-probe"}) == 0);
    const std::string config_path = "/tmp/opencode/probe-cli-validate2.json";
    write_file(config_path, R"({"config_version":1,"sources":{"pmu":{"enabled":true}}})");
    NX_CHECK(run_cli({"nexigen-probe", "--config", config_path, "--validate-config"}) == 0);
    NX_CHECK(run_cli({"nexigen-probe", "--config", "/tmp/opencode/missing-config.json",
                      "--validate-config"}) != 0);
    static_cast<void>(::unlink(config_path.c_str()));
}

} // namespace

void run_cli_tests() {
    test_cli_help_validate();
    test_cli_introspection();
    test_cli_offline();
}

} // namespace probe_test
