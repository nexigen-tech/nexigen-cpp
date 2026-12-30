// nexigen::com — identity of a fired WaitSet source (change add-com-waitset;
// change com-transport-backend-seam; spec com/waitset "Callback dispatch and
// source identity").
//
// The value a WaitSet callback receives: it identifies which attachment fired
// and, for a deadline attachment, whether the wake-up was the event or the
// elapsed deadline. Move-only, over an opaque backend attachment id.
#pragma once

#include <cstddef>
#include <format>
#include <string>
#include <utility>

#include <nexigen/com/pubsub/wait_set_guard.hpp>
#include <nexigen/com/transport_backend.hpp>

namespace nexigen::com {

/// @brief Identifies one WaitSet attachment inside the callback.
///
/// @note Spec `com/waitset`, requirements "Callback dispatch and source
///       identity" and "Deadline attachment".
class WaitSetAttachmentId {
public:
    /// @brief Copying is disabled: the id mirrors a move-only transport value.
    WaitSetAttachmentId(const WaitSetAttachmentId&) = delete;

    /// @brief Copy assignment is disabled: the id is move-only.
    WaitSetAttachmentId& operator=(const WaitSetAttachmentId&) = delete;

    /// @brief Move-construct an id, transferring the backend value.
    WaitSetAttachmentId(WaitSetAttachmentId&& other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)) {}

    /// @brief Move-assign an id, transferring the backend value.
    /// @return `*this`.
    WaitSetAttachmentId& operator=(WaitSetAttachmentId&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = std::exchange(other.handle_, nullptr);
        }
        return *this;
    }

    /// @brief Release the owned backend attachment id.
    ~WaitSetAttachmentId() { release(); }

    /// @brief Build the id that corresponds to a live attachment guard.
    ///
    /// @param guard Attachment guard whose source should be queried; must
    ///        outlive the returned id's use.
    /// @return The attachment id for that guard.
    [[nodiscard]] static WaitSetAttachmentId from_guard(const WaitSetGuard& guard) noexcept {
        backend::WaitSetAttachmentIdHandle handle = nullptr;
        static_cast<void>(
            backend::wait_set_attachment_id_from_guard(guard.backend_handle(), &handle));
        return WaitSetAttachmentId{handle};
    }

    /// @brief True when the source fired because a notification/event arrived.
    [[nodiscard]] bool has_event_from(const WaitSetGuard& guard) const noexcept {
        return backend::wait_set_attachment_id_has_event_from(handle_, guard.backend_handle());
    }

    /// @brief True when the source fired because its deadline elapsed.
    [[nodiscard]] bool has_missed_deadline(const WaitSetGuard& guard) const noexcept {
        return backend::wait_set_attachment_id_has_missed_deadline(handle_, guard.backend_handle());
    }

    /// @brief Stable hash for use as a map key.
    [[nodiscard]] std::size_t hash() const noexcept {
        return backend::wait_set_attachment_id_hash(handle_);
    }

    /// @brief Render the cold-path diagnostic string.
    [[nodiscard]] std::string to_string() const { return "WaitSetAttachmentId()"; }

private:
    friend class WaitSet;

    explicit WaitSetAttachmentId(backend::WaitSetAttachmentIdHandle handle) noexcept
        : handle_(handle) {}

    void release() noexcept {
        if (handle_ != nullptr) {
            backend::wait_set_attachment_id_drop(handle_);
            handle_ = nullptr;
        }
    }

    backend::WaitSetAttachmentIdHandle handle_{nullptr}; ///< Owned backend attachment id.
};

/// @brief Free helper mirroring `WaitSetAttachmentId::to_string()`.
[[nodiscard]] inline std::string to_string(const WaitSetAttachmentId& id) {
    return id.to_string();
}

} // namespace nexigen::com

/// @brief Formats a `WaitSetAttachmentId` as its diagnostic string.
template <>
struct std::formatter<nexigen::com::WaitSetAttachmentId> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::com::WaitSetAttachmentId& id, Ctx& ctx) const {
        const std::string text = id.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
