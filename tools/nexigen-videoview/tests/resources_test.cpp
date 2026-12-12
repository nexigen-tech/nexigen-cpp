// nexigen-videoview — ECO throttling and serialization tests (change
// video-streams).
#include <nlohmann/json.hpp>

#include "capture_stats.hpp"
#include <nexigen/viewer/resource_guard.hpp>
#include "resource_settings.hpp"
#include "suite.hpp"

namespace nexigen::videoview::tests {

void test_resources() {
    nexigen::viewer::ResourceGuardConfig config{};
    config.cpu_limit_percent = 50U;
    config.entry_windows = 1U;
    config.exit_windows = 1U;
    config.exit_ratio = 0.5;
    config.storm_rate = 1000U;
    config.window_ns = 1'000'000'000ULL;
    nexigen::viewer::ResourceGuard guard(config);
    NX_CHECK(guard.mode() == nexigen::viewer::ResourceMode::Normal);
    NX_CHECK(guard.observe(0U, 0U, 1U) == nexigen::viewer::ResourceMode::Normal);
    NX_CHECK(guard.observe(1'000'000'000ULL, 900'000'000ULL, 1U) ==
             nexigen::viewer::ResourceMode::Eco);
    NX_CHECK(guard.trigger() == nexigen::viewer::EcoTrigger::Cpu);
    NX_CHECK(guard.frame_interval_seconds() > 0.0);
    NX_CHECK(guard.recompute_due(1'000'000'000ULL));
    NX_CHECK(!guard.recompute_due(1'100'000'000ULL));
    NX_CHECK(guard.recompute_due(1'300'000'000ULL));
    NX_CHECK(guard.observe(2'000'000'000ULL, 900'000'000ULL, 1U) ==
             nexigen::viewer::ResourceMode::Normal);
    NX_CHECK(guard.trigger() == nexigen::viewer::EcoTrigger::None);
    guard.reset();
    NX_CHECK(guard.mode() == nexigen::viewer::ResourceMode::Normal);

    ResourceSettings settings{};
    settings.max_memory_mb = 128U;
    settings.cpu_limit_percent = 30U;
    settings.eco_frame_rate = 10U;
    NX_CHECK(settings.valid());
    const auto document = nlohmann::json(settings);
    ResourceSettings decoded{};
    from_json(document, decoded);
    NX_CHECK(decoded.max_memory_mb == 128U);
    NX_CHECK(decoded.cpu_limit_percent == 30U);
    NX_CHECK(decoded.eco_frame_rate == 10U);
    from_json(nlohmann::json{{"max_memory_mb", "wrong"}}, decoded);
    NX_CHECK(decoded.max_memory_mb == 128U);

    CaptureStats stats{};
    stats.frames_received = 10U;
    stats.frames_decoded = 8U;
    stats.frames_dropped = 2U;
    stats.decode_rejections = 1U;
    stats.transport_errors = 0U;
    stats.total_decode_ns = 800U;
    NX_CHECK(stats.average_decode_ns() == 100U);
    const auto stats_json = nlohmann::json(stats);
    CaptureStats stats_back{};
    from_json(stats_json, stats_back);
    NX_CHECK(stats_back.frames_received == 10U);
    NX_CHECK(stats_back.frames_dropped == 2U);
    NX_CHECK(stats_back.decode_rejections == 1U);
    from_json(nlohmann::json{{"frames_received", "wrong"}}, stats_back);
    NX_CHECK(stats_back.frames_received == 10U);
}

} // namespace nexigen::videoview::tests
