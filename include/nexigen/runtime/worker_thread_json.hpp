// nexigen::runtime — JSON surface for WorkerThread (change split-core-runtime,
// design D4). Split out of worker_thread.hpp so the thread utility is JSON-free
// and only a consumer that serialises worker state pays for nlohmann/json.
//
// A live worker is not reconstructible: there is deliberately no `from_json`.
#pragma once

#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/runtime/thread_management_json.hpp>
#include <nexigen/runtime/worker_thread.hpp>

namespace nexigen::runtime {

/// @brief Cold-path ADL JSON dump of the worker state.
///
/// @tparam Body Worker body type constrained by `WorkerBody`.
/// @param j JSON value overwritten with spec/ready/start_code/mask/report.
/// @param worker Worker to serialize.
/// @note Spec `core/worker-thread`, requirement "WorkerThread diagnostics follow
///       the serialization contract"; mandate 10.
template <WorkerBody Body>
inline void to_json(nlohmann::json& j, const WorkerThread<Body>& worker) {
    const ThreadApplyReport& report = worker.report();
    j = nlohmann::json{
        {"spec", worker.spec()},
        {"ready", worker.ready()},
        {"start_code", std::string(core::to_string(worker.start_code()))},
        {"mask", worker.mask()},
        {"report",
         nlohmann::json{
             {"requested", report.requested()},
             {"applied", report.applied()},
             {"failed", report.failed()},
             {"rollback_failed", report.rollback_failed()},
             {"first_error", std::string(core::to_string(report.first_error()))},
         }},
    };
}

} // namespace nexigen::runtime
