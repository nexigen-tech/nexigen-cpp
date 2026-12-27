#pragma once
#include "logging_config_drafts.hpp"
#include <nexigen/exec/control/execution_manager_logging.hpp>
#include <nexigen/logging/file_logger.hpp>
#include <string>
#include <string_view>
namespace nexigen::exec {
inline core::Status make_execution_manager_logger_config(
    const logging::Settings& settings, std::string_view primary_dir,
    std::string_view execution_manager_name, core::LogLevel level,
    const nexigen::runtime::CpuSet& background_cpus, logging::FileLogDraft& out) noexcept {
    const auto validated = ::nexigen::exec::make_execution_manager_logger_config(
        settings, primary_dir, execution_manager_name, level, background_cpus);
    if (!validated) {
        return std::unexpected(validated.error());
    }
    out.app_name = std::string(validated->app_name());
    out.base_dir = std::string(validated->base_dir());
    out.file_name = std::string(validated->file_name());
    out.policy = validated->policy();
    out.throttle = validated->throttle();
    out.file = validated->file();
    out.worker_thread = validated->worker_thread();
    return {};
}
} // namespace nexigen::exec
