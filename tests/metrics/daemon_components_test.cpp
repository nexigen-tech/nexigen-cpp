// nexigen::metrics — MetricsDaemon detail components: history writer
// (change add-metrics-daemon; spec metrics/metrics-daemon).
// No com dependency, so it runs in the standard metrics suite.

#include "metrics_test_support.hpp"

#include <cstdio>
#include <cstring>
#include <string>

#include <unistd.h>

#include <nexigen/metrics/detail/history_writer.hpp>
#include <nexigen/metrics/metric_frame.hpp>

namespace {

metrics::MetricFrame make_counter(const char* app, const char* metric, std::uint64_t value) {
    metrics::MetricFrame frame{};
    std::memcpy(frame.app_id, app, 4);
    frame.pid = 42;
    std::snprintf(frame.record.identity.meter_name, sizeof(frame.record.identity.meter_name),
                  "meter");
    std::snprintf(frame.record.identity.meter_version, sizeof(frame.record.identity.meter_version),
                  "1.0");
    std::snprintf(frame.record.identity.metric_name, sizeof(frame.record.identity.metric_name),
                  "%s", metric);
    frame.record.kind = metrics::MetricKind::Counter;
    frame.record.scalar.counter = value;
    return frame;
}

void test_history_append_and_rotation() {
    char path[] = "/tmp/nexigen_metrics_history_XXXXXX";
    const int fd = ::mkstemp(path);
    NX_CHECK(fd >= 0);
    if (fd < 0) {
        return;
    }
    ::close(fd);

    metrics::MetricFrame frame = make_counter("LIDR", "hist_metric", 11);
    const std::string line = metrics::detail::build_history_line(&frame, 1);
    NX_CHECK(line.find("hist_metric") != std::string::npos);
    NX_CHECK(line.find("\"record_count\":1") != std::string::npos);

    // A tiny quota forces rotation after the first line fills the file.
    metrics::detail::HistoryWriter writer{path, 64};
    NX_CHECK(writer.open());
    NX_CHECK(writer.append(line + "\n"));
    NX_CHECK(writer.append(line + "\n"));
    writer.flush();
    writer.close();

    const std::string rotated = std::string(path) + ".1";
    NX_CHECK(::access(rotated.c_str(), F_OK) == 0); // rotation happened
    ::unlink(path);
    ::unlink(rotated.c_str());
}

void test_daemon_components() {
    test_history_append_and_rotation();
}

} // namespace

void suite_daemon_components() {
    run_suite("daemon_components", test_daemon_components);
}
