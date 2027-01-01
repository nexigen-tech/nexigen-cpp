// nexigen::observe — private live-model offline/session/log helper declarations.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace nexigen::observe::detail {

void enrich_app_from_daemon_config(nlohmann::json& app, const std::string& run_dir);
void enrich_app_from_session_metadata(nlohmann::json& app, const std::string& session_path,
                                      const std::string& run_dir);
bool log_record_allowed(const nlohmann::json& record, std::string_view source,
                        std::string_view level, std::uint64_t since_ns, std::uint64_t until_ns);
std::string session_directory(const std::string& session_path, const std::string& run_dir,
                              std::string_view id);
bool collect_session_history(const std::string& dir, nlohmann::json& records, nlohmann::json& gaps,
                             bool& truncated);

} // namespace nexigen::observe::detail
