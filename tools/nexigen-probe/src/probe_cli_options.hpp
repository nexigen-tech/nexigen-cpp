// nexigen::tools::probe — private nexigen-probe CLI options and model.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/result.hpp>
#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_cli.hpp"
#include "nexigen/tools/probe/protocol/probe_source_kind.hpp"

namespace nexigen::tools::probe {

enum class CliMode {
    Default,
    Help,
    ValidateConfig,
    Status,
    Clients,
    Metrics,
    Values,
    Watch,
    OfflineCapture,
    OfflineInspect
};

struct CliOptions {
    CliMode mode = CliMode::Default;
    std::string config_path{};
    std::string offline_path{};
    bool has_source = false;
    protocol::ProbeSourceKind source = protocol::ProbeSourceKind::Pmu;
    std::string metric{};
    std::string entity{};
    std::string cgroup{};
    std::string device{};
    bool table = false;
};

core::Result<CliOptions, std::string> parse_cli(int argc, const char* const argv[]);

// Shared cold-path CLI helpers used by commands and offline capture units.
core::Result<ProbeConfig, std::string> load_config(const CliOptions& options,
                                                   bool default_disabled);
void print_json(const nlohmann::json& value);

} // namespace nexigen::tools::probe
