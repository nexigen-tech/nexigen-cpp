// nexigen::com — service identity (change add-com-module;
// change com-transport-backend-seam; spec com/service-management "Service
// naming").
//
// Transport-neutral value type carrying the service identity through an opaque
// backend handle. Validation (non-empty, no invalid content, length limit) is
// performed by the selected backend and surfaced through
// com::Error::InvalidArgument.
#pragma once

#include <format>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/transport_backend.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::com {

/// @brief Value type holding one service identity.
///
/// The name is validated by the selected transport backend, so business code
/// never names a transport type. Two copies compare equal by name, and every
/// port requires a valid `ServiceName` for creation.
///
/// @note Spec `com/service-management`, requirement "Service naming".
class ServiceName {
public:
    /// @brief Create a service name from a NUL-terminated string.
    ///
    /// @param name Candidate name; must be non-empty and syntactically valid
    ///        for the transport.
    /// @return The constructed name, or `com::Error::InvalidArgument` when the
    ///         backend rejects it, or another mapped `com::Error`.
    /// @note Spec `com/service-management`, requirement "Service naming".
    [[nodiscard]] static Result<ServiceName> create(const char* name) noexcept {
        if (name == nullptr) {
            return std::unexpected(Error::InvalidArgument);
        }
        std::size_t length = 0;
        while (length < 256U && name[length] != '\0') {
            ++length;
        }
        backend::ServiceNameHandle handle = nullptr;
        const Error error = backend::service_name_create(name, length, &handle);
        if (error != Error::Ok) {
            return std::unexpected(error);
        }
        return ServiceName{handle};
    }

    /// @brief Copy-construct a name; the copy compares equal to the original.
    ServiceName(const ServiceName& other) noexcept : handle_(nullptr) {
        if (other.handle_ != nullptr) {
            backend::ServiceNameHandle cloned = nullptr;
            if (backend::service_name_clone(other.handle_, &cloned) == Error::Ok) {
                handle_ = cloned;
            }
        }
    }

    /// @brief Copy-assign a name.
    /// @return `*this`.
    ServiceName& operator=(const ServiceName& other) noexcept {
        if (this != &other) {
            release();
            if (other.handle_ != nullptr) {
                backend::ServiceNameHandle cloned = nullptr;
                if (backend::service_name_clone(other.handle_, &cloned) == Error::Ok) {
                    handle_ = cloned;
                }
            }
        }
        return *this;
    }

    /// @brief Move-construct a name, transferring the backend value.
    ///
    /// The moved-from object is left in an unspecified state.
    ServiceName(ServiceName&& other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}

    /// @brief Move-assign a name, transferring the backend value.
    ///
    /// The moved-from object is left in an unspecified state.
    /// @return `*this`.
    ServiceName& operator=(ServiceName&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    /// @brief Release the owned backend name.
    ~ServiceName() { release(); }

    /// @brief Render the cold-path diagnostic string.
    ///
    /// @return The bare service name, matching the free helper and formatter.
    /// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
    [[nodiscard]] std::string to_string() const {
        if (handle_ == nullptr) {
            return {};
        }
        const std::size_t length = backend::service_name_copy(handle_, nullptr, 0U);
        std::string text(length, '\0');
        if (length > 0U) {
            static_cast<void>(backend::service_name_copy(handle_, text.data(), length));
        }
        return text;
    }

    /// @brief Compare two service names by their textual identity.
    ///
    /// @param other Name to compare against.
    /// @return `true` when both render the same name.
    /// @note Spec `com/service-management`, requirement "Service naming".
    [[nodiscard]] bool operator==(const ServiceName& other) const noexcept {
        if (handle_ == other.handle_) {
            return true;
        }
        if (handle_ == nullptr || other.handle_ == nullptr) {
            return false;
        }
        return backend::service_name_equal(handle_, other.handle_);
    }

    /// @brief Backend handle for the private transport seam.
    ///
    /// @return Opaque backend name handle; null for a moved-from value.
    /// @note Module-internal seam access used by the compiled facade/backend
    ///       boundary; business code must stay transport-agnostic.
    [[nodiscard]] backend::ServiceNameHandle backend_handle() const noexcept { return handle_; }

private:
    /// @brief Adopt an already-validated backend name handle.
    ///
    /// @param handle Backend name returned by `service_name_create()`.
    explicit ServiceName(backend::ServiceNameHandle handle) noexcept : handle_(handle) {}

    /// @brief Release the owned handle.
    void release() noexcept {
        if (handle_ != nullptr) {
            backend::service_name_drop(handle_);
            handle_ = nullptr;
        }
    }

    backend::ServiceNameHandle handle_{nullptr}; ///< Opaque backend name handle.
};

/// @brief Free helper mirroring `ServiceName::to_string()`.
///
/// @param name Name to render.
/// @return The service name text.
/// @note Mandate 9 (universal `to_string`); allocates, so cold path only.
[[nodiscard]] inline std::string to_string(const ServiceName& name) {
    return name.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `ServiceName` as its diagnostic string.
///
/// @note Mandate 11 (universal `std::formatter`); delegates to
///       `ServiceName::to_string()`, which allocates, so cold path only.
template <> struct std::formatter<nexigen::com::ServiceName> : std::formatter<std::string_view> {
    /// @brief Write the service name's text into the format context.
    ///
    /// @tparam Ctx `std::format` context type.
    /// @param name Service name to format.
    /// @param ctx Output context supplied by `std::format`.
    /// @return Iterator one past the last written character.
    template <class Ctx> auto format(const nexigen::com::ServiceName& name, Ctx& ctx) const {
        const std::string text = name.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
