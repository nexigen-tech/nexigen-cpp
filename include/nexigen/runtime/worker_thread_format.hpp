// nexigen::runtime — std::formatter surface for WorkerThread (mandate 11;
// change split-core-runtime, design D3).
//
// Kept out of `worker_thread.hpp` because `<format>` alone costs more than the
// header's compile-time budget; a consumer that formats a worker includes this
// header, the same pattern as the `_json` split. The diagnostic string itself
// stays in the main header via `to_string()`.
#pragma once

#include <format>
#include <string>
#include <string_view>

#include <nexigen/runtime/worker_thread.hpp>

/// @brief The worker formats as its diagnostic string (mandate 11).
///
/// @tparam Body Worker body type constrained by `nexigen::runtime::WorkerBody`.
/// @note Spec `core/worker-thread`, requirement "WorkerThread diagnostics follow
///       the serialization contract".
template <nexigen::runtime::WorkerBody Body>
struct std::formatter<nexigen::runtime::WorkerThread<Body>> : std::formatter<std::string_view> {
    /// @brief Format the worker as `worker.to_string()`.
    ///
    /// @tparam Ctx Format context type, for example `std::format_context`.
    /// @param worker Worker to render.
    /// @param ctx Format context receiving the output.
    /// @return Iterator past the last character written.
    template <class Ctx>
    auto format(const nexigen::runtime::WorkerThread<Body>& worker, Ctx& ctx) const {
        const std::string text = worker.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
