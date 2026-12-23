// nexigen::exec — out-of-line readiness and completion tracker definitions
// (change decompose-exec; spec exec/subareas).
//
// Cold-path, COM-free, single-threaded bookkeeping owned by the EM control
// thread. Moving these definitions out of the public header keeps the header
// declarative and gives nexigen_exec_state_control a compiled unit without
// changing the class, signatures or state-transition contract.
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/contracts/app_state.hpp>
#include <nexigen/exec/process/process_state.hpp>
#include <nexigen/exec/process/process_type.hpp>
#include <nexigen/exec/state/execution_state_tracker.hpp>
#include <nexigen/exec/state/state_dependent_startup_config.hpp>

namespace nexigen::exec {

void ExecutionStateTracker::register_process(std::string_view name, ProcessType type,
                                             bool reporting,
                                             const StateDependentStartupConfig* config,
                                             std::uint32_t attempt, bool optional) noexcept {
    if (Record* existing = find(name); existing != nullptr) {
        existing->type = type;
        existing->reporting = reporting;
        existing->config = config;
        existing->attempt = attempt;
        if (optional) {
            existing->optional = true;
        }
        return;
    }
    processes_.push_back(Record{std::string(name), type, reporting, optional, ProcessState::Idle,
                                false, config, attempt});
}

void ExecutionStateTracker::set_optional(std::string_view name, bool optional) noexcept {
    if (Record* record = find(name); record != nullptr) {
        record->optional = optional;
    }
}

bool ExecutionStateTracker::optional(std::string_view name) const noexcept {
    const Record* record = find(name);
    return record != nullptr && record->optional;
}

bool ExecutionStateTracker::report_execution_state(std::string_view name,
                                                   nexigen::contracts::AppState state) noexcept {
    Record* record = find(name);
    if (record == nullptr || record->type != ProcessType::Daemon || !record->reporting ||
        state != nexigen::contracts::AppState::Running ||
        (record->process_state != ProcessState::Starting &&
         record->process_state != ProcessState::Running)) {
        return false;
    }
    record->process_state = ProcessState::Running;
    record->failed = false;
    return true;
}

bool ExecutionStateTracker::on_exit(std::string_view name, int exit_code) noexcept {
    Record* record = find(name);
    if (record == nullptr) {
        return false;
    }
    record->process_state = ProcessState::Terminated;
    if (record->type == ProcessType::Oneshot && exit_code == 0) {
        record->failed = false;
        return true;
    }
    record->failed = true;
    return false;
}

void ExecutionStateTracker::on_stop(std::string_view name) noexcept {
    if (Record* record = find(name); record != nullptr) {
        record->process_state = ProcessState::Terminating;
        record->failed = false;
    }
}

void ExecutionStateTracker::on_launch(std::string_view name,
                                      const StateDependentStartupConfig* config,
                                      std::uint32_t attempt) noexcept {
    if (Record* record = find(name); record != nullptr) {
        record->failed = false;
        record->config = config;
        record->attempt = attempt;
        record->process_state = record->reporting ? ProcessState::Starting : ProcessState::Running;
    }
}

void ExecutionStateTracker::on_reaped(std::string_view name) noexcept {
    if (Record* record = find(name); record != nullptr) {
        record->failed = false;
        record->process_state = ProcessState::Terminated;
    }
}

void ExecutionStateTracker::on_start(std::string_view name) noexcept {
    on_launch(name);
}

nexigen::contracts::AppState ExecutionStateTracker::state(std::string_view name) const noexcept {
    const Record* record = find(name);
    if (record == nullptr) {
        return nexigen::contracts::AppState::Unknown;
    }
    switch (record->process_state) {
        case ProcessState::Running: return nexigen::contracts::AppState::Running;
        case ProcessState::Terminated:
            return record->failed ? nexigen::contracts::AppState::Failed
                                  : nexigen::contracts::AppState::Exited;
        case ProcessState::Idle:
        case ProcessState::Starting:
        case ProcessState::Terminating: return nexigen::contracts::AppState::Unknown;
    }
    return nexigen::contracts::AppState::Unknown;
}

ProcessState ExecutionStateTracker::process_state(std::string_view name) const noexcept {
    const Record* record = find(name);
    return record == nullptr ? ProcessState::Idle : record->process_state;
}

bool ExecutionStateTracker::reporting(std::string_view name) const noexcept {
    const Record* record = find(name);
    return record != nullptr && record->reporting;
}

const StateDependentStartupConfig*
ExecutionStateTracker::config(std::string_view name) const noexcept {
    const Record* record = find(name);
    return record == nullptr ? nullptr : record->config;
}

std::uint32_t ExecutionStateTracker::attempt(std::string_view name) const noexcept {
    const Record* record = find(name);
    return record == nullptr ? 0U : record->attempt;
}

bool ExecutionStateTracker::ready(std::string_view name) const noexcept {
    const Record* record = find(name);
    return record != nullptr && record->type == ProcessType::Daemon &&
           record->process_state == ProcessState::Running;
}

std::size_t ExecutionStateTracker::process_count() const noexcept {
    return processes_.size();
}

bool ExecutionStateTracker::run_confirmed() const noexcept {
    for (const Record& record : processes_) {
        if (!record.optional && !confirmed(record)) {
            return false;
        }
    }
    return true;
}

bool ExecutionStateTracker::run_confirmed(std::span<const std::string> names) const noexcept {
    for (const std::string& name : names) {
        const Record* record = find(name);
        if (record == nullptr || (!record->optional && !confirmed(*record))) {
            return false;
        }
    }
    return true;
}

std::string ExecutionStateTracker::to_string() const {
    std::string out = "ExecutionStateTracker(";
    for (std::size_t i = 0; i < processes_.size(); ++i) {
        if (i != 0U) {
            out += ", ";
        }
        out += std::format("{}/{}/{}", processes_[i].name,
                           nexigen::exec::to_string(processes_[i].type),
                           nexigen::exec::to_string(processes_[i].process_state));
    }
    out += ")";
    return out;
}

ExecutionStateTracker::Record* ExecutionStateTracker::find(std::string_view name) noexcept {
    for (Record& record : processes_) {
        if (record.name == name) {
            return &record;
        }
    }
    return nullptr;
}

const ExecutionStateTracker::Record*
ExecutionStateTracker::find(std::string_view name) const noexcept {
    for (const Record& record : processes_) {
        if (record.name == name) {
            return &record;
        }
    }
    return nullptr;
}

bool ExecutionStateTracker::confirmed(const Record& record) noexcept {
    if (record.type == ProcessType::Daemon) {
        return record.process_state == ProcessState::Running;
    }
    return record.process_state == ProcessState::Terminated && !record.failed;
}

std::string to_string(const ExecutionStateTracker& tracker) {
    return tracker.to_string();
}

} // namespace nexigen::exec
