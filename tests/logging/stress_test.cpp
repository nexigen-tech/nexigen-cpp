// Split from logging_test.cpp: nexigen::logging multi-thread stress.

#include "logging_test_support.hpp"
#include "../support/logging_config_drafts.hpp"

namespace {

constexpr int k_threads = 6;
constexpr int k_per_thread = 400;

/// Per-run scratch directory under the shared scratch root.
const char* stress_base() {
    alignas(64) static char base[512];
    static const bool initialized = [] {
        std::snprintf(base, sizeof base, "/tmp/opencode/nexigen-stress-%d", ::getpid());
        reset_path(base); // a recycled PID must not seed this run with stale files
        return true;
    }();
    (void)initialized;
    return base;
}

/// Verify each stress thread's sequence appears in ascending FIFO order.
[[nodiscard]] bool stress_file_per_thread_fifo(std::string_view content, int threads,
                                               int per_thread) {
    for (int t = 0; t < threads; ++t) {
        std::size_t cursor = 0;
        for (int i = 0; i < per_thread; ++i) {
            char needle[48];
            const int nn = std::snprintf(needle, sizeof needle, "stress t%d #%d\"}", t, i);
            const std::size_t pos =
                content.find(std::string_view(needle, static_cast<std::size_t>(nn)), cursor);
            if (pos == std::string_view::npos) {
                return false;
            }
            cursor = pos + static_cast<std::size_t>(nn);
        }
    }
    return true;
}

/// (a) FileLogger: exact per-thread content in the JSONL file.
void test_stress_file() {
    const char* sb = stress_base();
    // --- (a) FileLogger: verify exact per-thread content in the JSONL file.
    // Shard capacity 1024 > per-thread burst (400): under drained conditions
    // NOTHING drops (spec 7.1 acceptance), the flush barrier drains the pool.
    static FileLogger<1024, 128> fl{};
    {
        FileLogDraft cfg{};
        cfg.app_name = "stress";
        cfg.base_dir = sb;
        cfg.file_name = "stress.jsonl";
        cfg.policy.initial_level = LogLevel::Verbose;
        cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(fl.initialize(cfg).has_value());
        for (int i = 0; i < 5000 && !fl.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        NX_CHECK(fl.writer_started());
    }
    std::jthread workers[k_threads];
    for (int t = 0; t < k_threads; ++t) {
        workers[t] = std::jthread([t] { // fl is static: referenced, not captured
            for (int i = 0; i < k_per_thread; ++i) {
                fl.info("stress t{} #{}", t, i);
            }
        });
    }
    for (auto& w : workers) {
        w.join();
    }
    NX_CHECK(fl.flush().has_value());
    char fpath[560];
    std::snprintf(fpath, sizeof fpath, "%s/stress.jsonl", sb);
    alignas(64) static char fcontent[1 << 20];
    const int ffd = ::open(fpath, O_RDONLY);
    NX_CHECK(ffd >= 0);
    const std::size_t flen = ffd >= 0 ? read_all(ffd, fcontent, sizeof fcontent) : 0U;
    if (ffd >= 0) {
        ::close(ffd);
    }
    NX_CHECK(flen != 0U);
    const std::string_view fsv(fcontent, flen);
    bool all_present = true;
    for (int t = 0; t < k_threads; ++t) {
        for (int i = 0; i < k_per_thread; ++i) {
            char needle[48];
            // The trailing `"}` anchors at the message-field terminator so
            // "#1" cannot be matched inside "#10" (exactly-once verification).
            const int nn = std::snprintf(needle, sizeof needle, "stress t%d #%d\"}", t, i);
            if (fsv.find(std::string_view(needle, static_cast<std::size_t>(nn))) ==
                std::string_view::npos) {
                all_present = false;
            }
        }
    }
    // @scenario logging/multi-producer#All threads' records reach the sink
    NX_CHECK(all_present);
    NX_CHECK(stress_file_per_thread_fifo(fsv, k_threads, k_per_thread));
    NX_CHECK(file_line_count(fpath) == static_cast<std::size_t>(k_threads * k_per_thread));
    NX_CHECK(fl.dropped().total() == 0ULL); // flush drained every shard
    std::printf("stress: %d threads x %d records -> file sink, all present once, 0 dropped\n",
                k_threads, k_per_thread);
}

/// (b) ConsoleLogger: count distinct lines through a captured pipe.
void test_stress_console() {
    // --- (b) ConsoleLogger: count distinct lines through a captured pipe.
    int out_pipe[2]{};
    NX_CHECK(::pipe(out_pipe) == 0);
    const int saved_out = ::dup(STDOUT_FILENO);
    NX_CHECK(::dup2(out_pipe[1], STDOUT_FILENO) == STDOUT_FILENO);
    {
        static ConsoleLogger<32, 128> cl{};
        ConsoleLogDraft cfg{};
        cfg.policy.initial_level = LogLevel::Verbose;
        NX_CHECK(cl.initialize(cfg).has_value());
        for (int i = 0; i < 5000 && !cl.writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::jthread cw[k_threads];
        for (int t = 0; t < k_threads; ++t) {
            cw[t] = std::jthread([t] { // cl is static: referenced, not captured
                for (int i = 0; i < 16; ++i) {
                    cl.info("cstress t{} #{}", t, i);
                }
            });
        }
        for (auto& w : cw) {
            w.join();
        }
        NX_CHECK(cl.flush().has_value());
    }
    NX_CHECK(::dup2(saved_out, STDOUT_FILENO) == STDOUT_FILENO);
    ::close(saved_out);
    ::close(out_pipe[1]);
    alignas(64) static char cbuf[1 << 18];
    const std::size_t clen = read_all(out_pipe[0], cbuf, sizeof cbuf);
    ::close(out_pipe[0]);
    // @scenario logging/console-logger#Multi-threaded console logging completes
    NX_CHECK(count_char(cbuf, clen, '\n') == static_cast<std::size_t>(k_threads * 16));
    std::printf("stress: console sink delivered %d lines from %d producers\n", k_threads * 16,
                k_threads);
}

/// (c) Composite fan-out under concurrency: both leaves see everything.
void test_stress_composite() {
    const char* sb = stress_base();
    // --- (c) Composite fan-out under concurrency: both leaves see everything.
    alignas(64) static char comp_stress[512];
    std::snprintf(comp_stress, sizeof comp_stress, "%.400s/comp", sb);
    static_cast<void>(::mkdir(comp_stress, 0755));
    {
        static CompositeLogger<NullLogger, FileLogger<64, 128>> comp{};
        FileLogDraft cfg{};
        cfg.app_name = "cstress";
        cfg.base_dir = comp_stress;
        cfg.file_name = "c.jsonl";
        cfg.policy.initial_level = LogLevel::Verbose;
        cfg.file.rotation.kind = RotationSchedule::None;
        NX_CHECK(comp.get<1>().initialize(cfg).has_value());
        for (int i = 0; i < 5000 && !comp.get<1>().writer_started(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        std::jthread cw[k_threads];
        for (int t = 0; t < k_threads; ++t) {
            cw[t] = std::jthread([t] { // comp is static: referenced, not captured
                for (int i = 0; i < 50; ++i) {
                    comp.warning("fanout t{} #{}", t, i);
                }
            });
        }
        for (auto& w : cw) {
            w.join();
        }
        NX_CHECK(comp.flush().has_value());
        char cpath[560];
        std::snprintf(cpath, sizeof cpath, "%s/c.jsonl", comp_stress);
        NX_CHECK(file_line_count(cpath) == static_cast<std::size_t>(k_threads * 50));
        { // pack arguments survived the composite fold verbatim to the leaf
            alignas(64) static char cc[1 << 17];
            const int cfd = ::open(cpath, O_RDONLY);
            NX_CHECK(cfd >= 0);
            const std::size_t cn = cfd >= 0 ? read_all(cfd, cc, sizeof cc) : 0U;
            if (cfd >= 0) {
                ::close(cfd);
            }
            const std::string_view csv(cc, cn);
            NX_CHECK(csv.find("fanout t0 #0\"}") != std::string_view::npos);
            NX_CHECK(csv.find("fanout t5 #49\"}") != std::string_view::npos);
        }
        NX_CHECK(comp.get<1>().dropped().total() == 0ULL);
    }
    std::printf("stress: composite fan-out reached every leaf from %d producers\n", k_threads);
}

/// Multi-thread stress: file sink, console sink and composite fan-out
/// (spec logging/multi-producer).
void test_stress() {
    test_stress_file();
    test_stress_console();
    test_stress_composite();
}

} // namespace

void suite_stress() {
    run_suite("stress", test_stress);
}
