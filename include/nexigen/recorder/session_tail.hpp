// nexigen::recorder — bounded live .nxrec tail reader (change
// platform-status-snapshots; spec recorder/session-tail).
//
// Cold-path, single-consumer incremental reader over one session directory or
// bare segment. It never modifies session files and stays separate from the
// offline SessionReader/nexigen-export path.
#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/recorder/payload_decoder.hpp>
#include <nexigen/recorder/session_manifest.hpp>
#include <nexigen/recorder/session_tail_config.hpp>
#include <nexigen/recorder/session_tail_status.hpp>
#include <nexigen/recorder/tail_gap.hpp>
#include <nexigen/recorder/wire_types.hpp>

namespace nexigen::recorder {

/// @brief One validated record exposed by `SessionTail`.
///
/// Carries the validated header, payload bytes, segment offset and, when
/// payload decoding is enabled, the decoded representation from the embedded
/// schema/channel registry.
///
/// @note Spec `recorder/session-tail`, requirement "Tail decodes payloads from
///       the embedded schema registry".
struct SessionTailRecord {
    RecordHeader header{};            ///< Validated record header.
    std::uint64_t offset{0};          ///< Byte offset inside its segment.
    std::vector<std::byte> payload{}; ///< Validated payload bytes.
    PayloadView decoded{};            ///< Decoded payload when available.
    bool has_decoded{false};          ///< `true` when `decoded` is populated.
    std::string error{};              ///< Explicit decode error text, if any.

    /// @brief Cold-path diagnostic rendering.
    /// @return Text naming type, channel, offset, sequence and decode state.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper mirroring `SessionTailRecord::to_string`.
[[nodiscard]] inline std::string to_string(const SessionTailRecord& record) {
    return record.to_string();
}

namespace detail {

/// @brief Invoke a record callback in either supported shape and normalize bool/void.
template <class Fn>
[[nodiscard]] bool invoke_record_callback(Fn& fn, const SessionTailRecord& record) {
    if constexpr (requires { static_cast<bool>(fn(record)); }) {
        return static_cast<bool>(fn(record));
    } else if constexpr (requires { fn(record); }) {
        fn(record);
        return true;
    } else if constexpr (requires {
                             static_cast<bool>(fn(record.header,
                                                  std::span<const std::byte>(record.payload),
                                                  record.offset));
                         }) {
        return static_cast<bool>(
            fn(record.header, std::span<const std::byte>(record.payload), record.offset));
    } else {
        fn(record.header, std::span<const std::byte>(record.payload), record.offset);
        return true;
    }
}

/// @brief Invoke a gap callback and normalize bool/void.
template <class Fn> [[nodiscard]] bool invoke_gap_callback(Fn& fn, const TailGap& gap) {
    if constexpr (requires { static_cast<bool>(fn(gap)); }) {
        return static_cast<bool>(fn(gap));
    } else {
        fn(gap);
        return true;
    }
}

} // namespace detail

/// @brief Live bounded reader over one `.nxrec` session.
///
/// Single caller/reader thread; owns no locks or atomics. Each `poll` reads at
/// most the configured per-poll record/byte budgets, keeps an incomplete tail
/// in a bounded pending buffer, validates header/payload CRC-32C, emits stored
/// `GapMarker` records as `TailGap`, and discovers rotated/added segments.
///
/// @note Spec `recorder/session-tail`, requirement "Live tail follows records,
///       rotation, and partial tails".
class SessionTail {
public:
    /// @brief Record callback shape used internally.
    using RecordCallback = std::function<bool(const SessionTailRecord&)>;
    /// @brief Gap callback shape used internally.
    using GapCallback = std::function<bool(const TailGap&)>;

    /// @brief Batch returned by the no-callback `poll()` overload.
    struct PollBatch {
        std::vector<SessionTailRecord> records{}; ///< Emitted records in stream order.
        std::vector<TailGap> gaps{};              ///< Emitted gaps in stream order.
    };

    /// @brief Open a session directory or bare `.nxrec` segment.
    ///
    /// @param path Session directory or bare segment file.
    /// @param config Poll configuration; validated before opening any file.
    /// @return The tail, or `InvalidArgument` for invalid config/name,
    ///         `NotFound`/`SystemError` when the manifest/segment is unreadable.
    /// @note Spec `recorder/session-tail`, requirement "Invalid tail
    ///       configuration is rejected".
    [[nodiscard]] static core::Result<SessionTail> open(std::string_view path,
                                                        SessionTailConfig config = {}) noexcept;

    /// @brief Open one bare `.nxrec` segment explicitly.
    /// @param rec_path Path to the `.nxrec` file.
    /// @param config Poll configuration.
    /// @return The tail, or a validation/open error.
    [[nodiscard]] static core::Result<SessionTail>
    open_segment(std::string_view rec_path, SessionTailConfig config = {}) noexcept;

    /// @brief Copying is disabled: the tail owns reader state and pending bytes.
    SessionTail(const SessionTail&) = delete;
    /// @brief Copy assignment is disabled.
    SessionTail& operator=(const SessionTail&) = delete;
    /// @brief Move-construct the tail state.
    SessionTail(SessionTail&&) noexcept;
    /// @brief Move-assign the tail state.
    SessionTail& operator=(SessionTail&&) noexcept;
    /// @brief Release the reader state.
    ~SessionTail();

    /// @brief Poll once with custom record and gap callbacks.
    ///
    /// Callback invocation supports `(const SessionTailRecord&)` or the
    /// offline-reader shape `(const RecordHeader&, std::span<const std::byte>,
    /// std::uint64_t)` for records, and `(const TailGap&)` for gaps. A callback
    /// returning `false` stops the current poll before its next emission.
    /// Returning void continues.
    ///
    /// @tparam RecordCb Callback receiving emitted records.
    /// @tparam GapCb Callback receiving emitted gaps.
    /// @param on_record Record callback.
    /// @param on_gap Gap callback.
    /// @return Number of records and gaps emitted, or an explicit decode error
    ///         (`NotFound`/`UnsupportedFormat`) naming channel and schema id.
    /// @note Spec `recorder/session-tail`, requirement "Tail read-through is
    ///       bounded".
    template <class RecordCb, class GapCb>
    [[nodiscard]] core::Result<std::size_t> poll(RecordCb&& on_record, GapCb&& on_gap) noexcept {
        return poll_dispatch(
            [&on_record](const SessionTailRecord& record) -> bool {
                return detail::invoke_record_callback(on_record, record);
            },
            [&on_gap](const TailGap& gap) -> bool {
                return detail::invoke_gap_callback(on_gap, gap);
            });
    }

    /// @brief Poll once and collect emitted records/gaps into a batch.
    /// @return The batch, or an explicit decode error.
    [[nodiscard]] core::Result<PollBatch> poll() noexcept;

    /// @brief Current status/diagnostic snapshot.
    [[nodiscard]] const SessionTailStatus& status() const noexcept;
    /// @brief Immutable configuration of this tail.
    [[nodiscard]] const SessionTailConfig& config() const noexcept;
    /// @brief Last opened/refreshed session manifest.
    [[nodiscard]] const SessionManifest& manifest() const noexcept;
    /// @brief Last explicit decode/read error text, empty after success.
    [[nodiscard]] std::string_view last_error() const noexcept;

    /// @brief Cold-path diagnostic rendering.
    /// @return Text combining status and configuration.
    [[nodiscard]] std::string to_string() const;

private:
    friend void to_json(nlohmann::json& j, const SessionTail& tail);
    friend void from_json(const nlohmann::json& j, SessionTail& tail) noexcept;

    struct Impl;
    explicit SessionTail(std::unique_ptr<Impl> impl) noexcept;

    /// @brief Run one bounded poll with type-erased callbacks.
    [[nodiscard]] core::Result<std::size_t> poll_dispatch(RecordCallback on_record,
                                                          GapCallback on_gap) noexcept;

    std::unique_ptr<Impl> impl_{}; ///< Compiled reader state.
};

/// @brief Free helper mirroring `SessionTail::to_string`.
[[nodiscard]] inline std::string to_string(const SessionTail& tail) {
    return tail.to_string();
}

/// @brief Serialize a tail diagnostic (delegates to its status snapshot).
/// @param j Destination JSON value.
/// @param tail Tail to encode.
/// @note Mandate 10; cold path only.
void to_json(nlohmann::json& j, const SessionTail& tail);

/// @brief Parse tail diagnostics from JSON without throwing.
/// @param j Source JSON value; hostile input leaves the tail state unchanged.
/// @param tail Destination.
/// @note Mandate 10; safe under `JSON_NOEXCEPTION=1`.
void from_json(const nlohmann::json& j, SessionTail& tail) noexcept;

} // namespace nexigen::recorder

/// @brief `std::formatter` for `SessionTail` (mandate 11).
template <>
struct std::formatter<nexigen::recorder::SessionTail> : std::formatter<std::string_view> {
    /// @brief Format the tail through its diagnostic member.
    template <class Ctx> auto format(const nexigen::recorder::SessionTail& tail, Ctx& ctx) const {
        const std::string text = tail.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
