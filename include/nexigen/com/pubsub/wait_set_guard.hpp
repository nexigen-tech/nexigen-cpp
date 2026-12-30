// nexigen::com — RAII attachment handle for WaitSet (change add-com-waitset;
// change com-transport-backend-seam; spec com/waitset "Attachment lifecycle").
//
// The handle returned by WaitSet::attach_*: it keeps one source attached for
// as long as it lives and detaches it on destruction. Move-only, over an
// opaque backend guard handle.
#pragma once

#include <format>
#include <string>
#include <utility>

#include <nexigen/com/transport_backend.hpp>

namespace nexigen::com {

/// @brief Forward declaration of the id a WaitSet callback receives.
class WaitSetAttachmentId;

/// @brief RAII attachment guard: detaches its source when dropped.
///
/// @note Spec `com/waitset`, requirement "Attachment lifecycle".
class WaitSetGuard {
public:
    /// @brief Copying is disabled: one guard owns one attachment.
    WaitSetGuard(const WaitSetGuard&) = delete;

    /// @brief Copy assignment is disabled: one guard owns one attachment.
    WaitSetGuard& operator=(const WaitSetGuard&) = delete;

    /// @brief Move-construct a guard, transferring the attachment.
    WaitSetGuard(WaitSetGuard&& other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}

    /// @brief Move-assign a guard, transferring the attachment.
    /// @return `*this`.
    WaitSetGuard& operator=(WaitSetGuard&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    /// @brief Detach the attachment.
    ~WaitSetGuard() { release(); }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const { return "WaitSetGuard()"; }

    /// @brief Backend handle for the private transport seam.
    /// @return Opaque backend guard handle.
    [[nodiscard]] backend::WaitSetGuardHandle backend_handle() const noexcept { return handle_; }

private:
    friend class WaitSet;
    friend class WaitSetAttachmentId;

    explicit WaitSetGuard(backend::WaitSetGuardHandle handle) noexcept : handle_(handle) {}

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::wait_set_guard_drop(handle_);
            handle_ = nullptr;
        }
    }

    backend::WaitSetGuardHandle handle_{nullptr}; ///< Owned backend attachment guard.
};

/// @brief Free helper mirroring `WaitSetGuard::to_string()`.
[[nodiscard]] inline std::string to_string(const WaitSetGuard& guard) {
    return guard.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `WaitSetGuard` as its diagnostic string.
template <> struct std::formatter<nexigen::com::WaitSetGuard> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::com::WaitSetGuard& guard, Ctx& ctx) const {
        const std::string text = guard.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
