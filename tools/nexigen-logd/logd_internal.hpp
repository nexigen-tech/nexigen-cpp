// nexigen::tools::logd_daemon — private shared state and declarations.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

#include <dirent.h>
#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/boot_identity.hpp>
#include <nexigen/chrono/time_base_clock.hpp>
#include <nexigen/chrono/civil_time.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/core/fixed_writer.hpp>
#include <nexigen/core/result.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/logging/com_logger.hpp>
#include <nexigen/logging/log_daemon_config.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>

#include "nexigen-logd/session_counters.hpp"

namespace nexigen::tools::logd_daemon {

namespace com = nexigen::com;
namespace logd = nexigen::logd;
namespace logging = nexigen::logging;
namespace core = nexigen::core;
namespace chrono = nexigen::chrono;

extern std::atomic<bool> g_stop;
void signal_handler(int);

constexpr std::size_t kHourDirCap = 1024U;
constexpr std::size_t kActivePathCap = 1088U;
constexpr std::size_t kBufSz = 65536U;

/// Open log file plus the pending batch, size/archive state and diagnostics.
///
/// The active file is `<hour_dir>/nexigen.jsonl`; size rotation renames it to
/// `<hour_dir>/nexigen.<n>.jsonl` and opens a fresh active file. All fields are
/// owned by the daemon thread; rotation, formatting and the batch buffer have a
/// single writer by construction.
struct Sink {
    int fd{-1};
    std::int64_t hour_key{0};               ///< UTC hour key of the open (or intended) file
    std::size_t used{0};                    ///< bytes pending in `buffer`
    std::uint64_t bytes_in_file{0};         ///< bytes already written to `fd`
    std::uint64_t max_file_bytes{0};        ///< active-file ceiling; 0 disables
    std::uint32_t max_archive_files{0};     ///< retained archives; 0 = unlimited
    std::uint64_t segment{0};               ///< last archive index in this hour
    logd::SessionCounters counters{};       ///< storage/skip accounting and exit rule
    char hour_dir[kHourDirCap]{};           ///< current hour directory
    char active_path[kActivePathCap]{};     ///< "<hour_dir>/nexigen.jsonl"
    char last_error_op[16]{};               ///< last reported storage operation
    char last_error_path[kActivePathCap]{}; ///< last reported path
    std::chrono::steady_clock::time_point last_flush{}; ///< last time-based flush
    alignas(64) char buffer[kBufSz]{};
};

/// Result of reading and parsing one daemon config file.
struct ConfigLoad {
    core::Status status{};                 ///< Parse result.
    core::SettingsDiagnostic diagnostic{}; ///< Offending field on parse failure.
    bool malformed_json{false};            ///< True when the file is not valid JSON.
    bool non_object{false};                ///< True when the root is not a JSON object.
    std::optional<logging::ValidatedLogDaemonConfig> config{}; ///< Parsed valid config.
};

/// Parsed command line. `--help` reports an early exit code through the return
/// value; everything else fills the options.
struct Options {
    const char* config_path{nullptr};
};

void open_initial(Sink& sink, const std::string& log_dir, std::int64_t utc_offset_ns) noexcept;
void drain_subscriber(com::Subscriber<logging::LogFrame, com::TransportHeader>& sub,
                      const logging::ValidatedLogDaemonConfig& cfg, std::int64_t utc_offset_ns,
                      Sink& sink);
void flush_and_close(Sink& sink);
ConfigLoad load_config(const char* path) noexcept;
[[nodiscard]] std::optional<int> parse_args(int argc, char* argv[], Options& options);
int run_session(const logging::ValidatedLogDaemonConfig& cfg);
int run_daemon(const Options& options);

} // namespace nexigen::tools::logd_daemon
