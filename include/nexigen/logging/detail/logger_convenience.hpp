// nexigen::logging — shared CRTP mixin for the six severity convenience
// methods (change extract-logger-convenience-mixin, design D1-D3).
//
// LoggerCore, NullLogger and CompositeLogger each hand-wrote
// verbose/debug/info/warning/error/fatal as a one-line forward to
// log(level, fmt, args...). This mixin owns those six methods once: each
// forwards the already-constructed FormatWithLocation to Derived::log, so the
// call-site location (captured by the FormatWithLocation consteval constructor
// at the convenience call site) is preserved and no mixin frame is recorded.
//
// Everything here is internal (`detail`) and header-only; the mixin adds no
// data, no virtual dispatch and no hot-path cost — each method is a noexcept
// template that inlines through Derived::log.
#pragma once

#include <utility>

#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/detail/format_param.hpp>

namespace nexigen::logging::detail {

/// @brief CRTP mixin providing the six severity convenience methods.
///
/// A conforming logger inherits this mixin and supplies
/// `log(LogLevel, format_param_t<Args...>, Args&&...)`; the mixin then provides
/// `verbose`/`debug`/`info`/`warning`/`error`/`fatal` as `noexcept` forwards.
/// The `FormatWithLocation` wrapper is forwarded unchanged, so the source
/// location captured at the convenience call site is the one recorded — never a
/// mixin frame.
///
/// @tparam Derived Logger type exposing the explicit-level `log` entry.
/// @note Spec `logging/logger-concept`, requirements "Logger concept
///       convenience methods" and "Convenience methods carry call-site
///       location".
template <class Derived>
class LoggerConvenience {
public:
    /// @brief Enqueue a `Verbose` record through `Derived::log`.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values forwarded to `Derived::log`.
    template <class... Args>
    void verbose(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        static_cast<Derived*>(this)->log(core::LogLevel::Verbose, fmt,
                                         std::forward<Args>(args)...);
    }

    /// @brief Enqueue a `Debug` record through `Derived::log`.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values forwarded to `Derived::log`.
    template <class... Args>
    void debug(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        static_cast<Derived*>(this)->log(core::LogLevel::Debug, fmt,
                                         std::forward<Args>(args)...);
    }

    /// @brief Enqueue an `Info` record through `Derived::log`.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values forwarded to `Derived::log`.
    template <class... Args>
    void info(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        static_cast<Derived*>(this)->log(core::LogLevel::Info, fmt,
                                         std::forward<Args>(args)...);
    }

    /// @brief Enqueue a `Warning` record through `Derived::log`.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values forwarded to `Derived::log`.
    template <class... Args>
    void warning(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        static_cast<Derived*>(this)->log(core::LogLevel::Warning, fmt,
                                         std::forward<Args>(args)...);
    }

    /// @brief Enqueue an `Error` record through `Derived::log`.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values forwarded to `Derived::log`.
    template <class... Args>
    void error(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        static_cast<Derived*>(this)->log(core::LogLevel::Error, fmt,
                                         std::forward<Args>(args)...);
    }

    /// @brief Enqueue a `Fatal` record through `Derived::log`.
    ///
    /// @tparam Args Argument types deduced from the trailing values.
    /// @param fmt Checked format literal plus the caller's source location.
    /// @param args Values forwarded to `Derived::log`.
    template <class... Args>
    void fatal(detail::format_param_t<Args...> fmt, Args&&... args) noexcept {
        static_cast<Derived*>(this)->log(core::LogLevel::Fatal, fmt,
                                         std::forward<Args>(args)...);
    }
};

} // namespace nexigen::logging::detail
