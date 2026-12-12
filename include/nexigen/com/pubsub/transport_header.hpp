// nexigen::com — transport sequence header for telemetry pub/sub services
// (change record-telemetry-sessions; spec com/publish-subscribe "Transport
// sequence header").
//
// The header travels beside the payload in the iceoryx2 user header. The
// publisher increments `sequence` on every send; subscribers compare it per
// publisher to report how many samples were missed.
#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json_fwd.hpp>

namespace nexigen::com {

/// @brief Publisher identity and per-publisher sequence.
///
/// `publisher_id` changes on every publisher construction, so a restart starts
/// a new sequence baseline. The header is trivially copyable and pointer-free.
///
/// @note Spec `com/publish-subscribe`, requirement "Transport sequence header".
struct TransportHeader {
    char app_id[16]{};             ///< Sixteen-byte application code (zero-filled).
    std::uint32_t pid{0};          ///< Publisher process id.
    std::uint64_t publisher_id{0}; ///< Unique per publisher construction.
    std::uint64_t sequence{0};     ///< Monotonic send counter.

    /// @brief The application code as a bounded view.
    ///
    /// @return Up to sixteen bytes, trimmed at the first NUL.
    [[nodiscard]] std::string_view app_id_text() const noexcept {
        std::size_t n = 0;
        while (n < sizeof(app_id) && app_id[n] != '\0') {
            ++n;
        }
        return std::string_view(app_id, n);
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable header summary.
    /// @note Defined in `src/com/pubsub/transport_header.cpp`.
    [[nodiscard]] std::string to_string() const;
};

static_assert(sizeof(TransportHeader) == 40U);
static_assert(std::is_trivially_copyable_v<TransportHeader>);

/// @brief Free ADL diagnostic helper.
/// @note Defined in `src/com/pubsub/transport_header.cpp`.
[[nodiscard]] std::string to_string(const TransportHeader& header);

/// @brief Cold-path JSON writer.
/// @note Mandate 10; defined in `src/com/pubsub/transport_header.cpp`.
void to_json(nlohmann::json& j, const TransportHeader& header);

/// @brief Hostile-input-safe JSON reader: wrong types leave the destination unchanged.
/// @note Defined in `src/com/pubsub/transport_header.cpp`.
void from_json(const nlohmann::json& j, TransportHeader& header) noexcept;

} // namespace nexigen::com

/// @brief `std::formatter` rendering the header diagnostic.
template <>
struct std::formatter<nexigen::com::TransportHeader> : std::formatter<std::string_view> {
    template <class Ctx> auto format(const nexigen::com::TransportHeader& value, Ctx& ctx) const {
        const std::string text = value.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
