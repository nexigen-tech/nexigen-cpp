// nexigen::app — application creation failure vocabulary (change
// add-supervised-application-runtime; spec app/supervision).
//
// `Application::create` crosses two error domains: startup failures use
// `core::ErrorCode`, while supervision channel construction reports a
// `com::Error`. This value keeps the transport error visible instead of
// collapsing it into a generic system failure.
#pragma once

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/core/result.hpp>

namespace nexigen::app {

/// @brief Failure returned by `Application::create`.
///
/// `code` is the application-level failure used for control flow; `transport`
/// is present when a supervision channel or endpoint could not be opened, so a
/// caller can inspect the exact `com::Error` instead of a mapped code.
///
/// @note Spec `app/supervision`, requirement "Supervision handles are
///       constructed once and fail-fast".
/// @note Mandate 9 (`to_string`) and mandate 11 (`std::formatter`); cold path
///       only.
struct ApplicationCreateError {
    core::ErrorCode code{core::ErrorCode::Ok}; ///< Application-level failure.
    std::optional<com::Error> transport{};     ///< Present for transport failures.
    std::string message{};                     ///< Operator-facing cause, when known.

    /// @brief Construct a non-transport failure.
    ApplicationCreateError() noexcept = default;

    /// @brief Construct from a core failure code.
    ///
    /// @param value Application-level failure.
    /// @param text Operator-facing cause text; empty when the code is enough.
    explicit ApplicationCreateError(core::ErrorCode value, std::string text = {})
        : code(value), message(std::move(text)) {}

    /// @brief Construct a failure carrying its original transport error.
    ///
    /// @param value Mapped application-level failure.
    /// @param error Original transport error.
    /// @param text Operator-facing cause text; empty when the code is enough.
    ApplicationCreateError(core::ErrorCode value, com::Error error, std::string text = {})
        : code(value), transport(error), message(std::move(text)) {}

    /// @brief Build a failure from a transport error, preserving it and mapping
    ///        a control-flow code.
    ///
    /// @param error Transport error to preserve.
    /// @param text Operator-facing cause text; empty when the code is enough.
    /// @return The mapped failure carrying @p error.
    [[nodiscard]] static ApplicationCreateError from_transport(com::Error error,
                                                               std::string text = {}) noexcept {
        core::ErrorCode code = core::ErrorCode::SystemError;
        if (error == com::Error::InvalidArgument) {
            code = core::ErrorCode::InvalidArgument;
        } else if (error == com::Error::ServiceNotFound) {
            code = core::ErrorCode::NotFound;
        }
        return ApplicationCreateError{code, error, std::move(text)};
    }

    /// @brief Whether the failure carries an original transport error.
    ///
    /// @return `true` when `transport` is engaged.
    [[nodiscard]] bool has_transport_error() const noexcept { return transport.has_value(); }

    /// @brief Render the failure as a cold-path diagnostic string.
    ///
    /// @return Text naming the application-level code and, when present, the
    ///         transport error.
    /// @note Mandate 9; allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        std::string text = "ApplicationCreateError(code=";
        text.append(core::to_string(code));
        if (transport.has_value()) {
            text += ", transport=";
            text.append(com::to_string(*transport));
        }
        if (!message.empty()) {
            text += ", message=";
            text += message;
        }
        text += ")";
        return text;
    }

    /// @brief Text the CLI layer prints for this failure.
    ///
    /// Returns the stored cause text when present, otherwise the structured
    /// `to_string()` form. Cold path only.
    ///
    /// @return Operator-facing failure text.
    [[nodiscard]] std::string user_message() const {
        return message.empty() ? to_string() : message;
    }

    /// @brief Compare two creation failures.
    ///
    /// @return `true` when both the code and the transport slot are equal.
    friend bool operator==(const ApplicationCreateError&, const ApplicationCreateError&) = default;

    /// @brief Compare the application-level code.
    ///
    /// @param lhs Failure to inspect.
    /// @param rhs Code to compare.
    /// @return `true` when the failure's code equals @p rhs.
    friend bool operator==(const ApplicationCreateError& lhs, core::ErrorCode rhs) noexcept {
        return lhs.code == rhs;
    }

    /// @brief Compare the application-level code (mirrored form).
    ///
    /// @param lhs Code to compare.
    /// @param rhs Failure to inspect.
    /// @return `true` when @p lhs equals the failure's code.
    friend bool operator==(core::ErrorCode lhs, const ApplicationCreateError& rhs) noexcept {
        return lhs == rhs.code;
    }
};

/// @brief Free helper mirroring `ApplicationCreateError::to_string()`.
///
/// @param error Failure to render.
/// @return The same text the member returns.
/// @note Mandate 9; cold path only.
[[nodiscard]] inline std::string to_string(const ApplicationCreateError& error) {
    return error.to_string();
}

} // namespace nexigen::app

/// @brief `std::formatter` for `ApplicationCreateError`.
///
/// @note Mandate 11; cold path only.
template <>
struct std::formatter<nexigen::app::ApplicationCreateError> : std::formatter<std::string_view> {
    /// @brief Write the failure diagnostic into the format context.
    ///
    /// @tparam Ctx Format context type.
    /// @param error Failure to render.
    /// @param ctx Output context supplied by `std::format`.
    /// @return Iterator one past the last written character.
    template <class Ctx>
    auto format(const nexigen::app::ApplicationCreateError& error, Ctx& ctx) const {
        const std::string text = error.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
