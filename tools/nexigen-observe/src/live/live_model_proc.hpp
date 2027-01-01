// nexigen::observe — private live-model proc/cgroup/rlimit/scheduling helpers.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/contracts/metric_labels.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/observe/gap_reason.hpp>

namespace nexigen::observe::detail {

std::uint64_t now_mono_raw() noexcept;
bool read_small(const std::string& path, std::string& out);
nlohmann::json labels_to_json(const contracts::MetricLabels& labels);
GapReason map_metric_gap(metrics::MetricGapReason reason) noexcept;
std::string metric_key(const metrics::MetricFrame& frame);
std::string file_text_field(const nlohmann::json& object, std::string_view key);
nlohmann::json read_json_file(const std::string& path);
std::vector<std::string> session_directories(const std::string& base);
std::int64_t saturating_utc(std::uint64_t mono_ns, bool resolved, std::int64_t offset_ns);
nlohmann::json build_scheduling_row(const std::string& proc_root, const std::string& cgroup_root,
                                    const exec::SuiteStatusSnapshot& em,
                                    const nlohmann::json& metadata, const nlohmann::json& app);

} // namespace nexigen::observe::detail
