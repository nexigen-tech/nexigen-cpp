// nexigen::com — error vocabulary (change add-com-module;
// spec com/service-management "Error vocabulary").
//
// Own error enum, deliberately separate from core::ErrorCode: the com module
// reports its transport failures in its own vocabulary so the IPC layer does
// not widen the core error surface. Full conversion set (mandates 9-11):
// constexpr to_string/from_string over core::EnumTraits, non-throwing ADL
// to_json/from_json under JSON_NOEXCEPTION=1, and the shared generic
// std::formatter.
#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_engine.hpp>
#include <nexigen/core/serialization_mandate.hpp>

// Forward declarations of the pinned iceoryx2 scoped error enums mapped by
// the COM error-mapping declarations below. All are fixed `std::uint8_t`
// scoped enums in iceoryx2; the heavy transport header stays out of this
// vocabulary header and out of its include closure.
namespace iox2 {
enum class NodeCreationFailure : std::uint8_t;
enum class PublishSubscribeCreateError : std::uint8_t;
enum class PublishSubscribeOpenOrCreateError : std::uint8_t;
enum class PublisherCreateError : std::uint8_t;
enum class SubscriberCreateError : std::uint8_t;
enum class LoanError : std::uint8_t;
enum class SendError : std::uint8_t;
enum class ReceiveError : std::uint8_t;
enum class RequestResponseOpenOrCreateError : std::uint8_t;
enum class ServerCreateError : std::uint8_t;
enum class ClientCreateError : std::uint8_t;
enum class EventOpenOrCreateError : std::uint8_t;
enum class NotifierCreateError : std::uint8_t;
enum class NotifierNotifyError : std::uint8_t;
enum class RequestSendError : std::uint8_t;
enum class BlackboardCreateError : std::uint8_t;
enum class BlackboardOpenError : std::uint8_t;
enum class WriterCreateError : std::uint8_t;
enum class ReaderCreateError : std::uint8_t;
enum class EntryHandleMutError : std::uint8_t;
enum class EntryHandleError : std::uint8_t;
enum class WaitSetCreateError : std::uint8_t;
enum class WaitSetAttachmentError : std::uint8_t;
enum class WaitSetRunError : std::uint8_t;
enum class ListenerCreateError : std::uint8_t;
enum class ListenerWaitError : std::uint8_t;
namespace bb {
enum class SemanticStringError : std::uint8_t;
} // namespace bb
} // namespace iox2

namespace nexigen::com {

/// @brief Transport failures reported by the communication layer.
///
/// A vocabulary deliberately separate from `core::ErrorCode`: `com` reports
/// its IPC failures in its own enum so the transport layer does not widen the
/// core error surface. Every value round-trips through the project conversion
/// set (`to_string`/`from_string`, ADL `to_json`/`from_json`, and the shared
/// `std::formatter`).
///
/// @note Spec `com/service-management`, requirement "Error vocabulary".
///       Mandates 9/10/11 cover `to_string`, the ADL JSON pair, and the
///       generic `std::formatter`. Enumerator order is the canonical name
///       table order; an out-of-range cast renders `Unknown`.
enum class Error : std::uint8_t {
    Ok,                     ///< Success.
    ServiceAlreadyExists,   ///< create() collided with an existing service name.
    ServiceNotFound,        ///< open() found no such service.
    CreationFailed,         ///< Port/service creation failed for any other reason.
    ConnectionFailure,      ///< A connected peer disappeared or could not be reached.
    IncompatibleTypeLayout, ///< Payload type name/size/alignment mismatch on connect.
    OutOfSamples,           ///< The shared-memory loan pool is exhausted.
    UnableToDeliver,        ///< send() could not deliver (connection/delivery policy).
    Timeout,                ///< A synchronous operation exceeded its deadline.
    InvalidArgument,        ///< Caller-supplied value violated a precondition.
    Unknown,                ///< Unmapped underlying transport error.
    InvalidState,           ///< The requested operation is not valid in the current state.
};

/// @brief `std::expected` result over the `com` error vocabulary.
///
/// @tparam T Success value type.
/// @tparam E Error type; defaults to `com::Error`.
/// @note Spec `com/service-management`, requirement "Error vocabulary". The
///       never-`value()` rule of the project applies: callers test the result
///       and handle the error branch instead of extracting the value blindly.
template <class T, class E = Error> using Result = std::expected<T, E>;

/// @brief `std::expected` status with no success value.
///
/// Holds either an empty success or one `com::Error`.
///
/// @note Spec `com/service-management`, requirement "Error vocabulary".
using Status = std::expected<void, Error>;

} // namespace nexigen::com

// Vocabulary table for core::enum_name/enum_value (change refactor-enum-traits-helper).
namespace nexigen::core {

/// @brief Vocabulary table binding `com::Error` to its canonical names.
///
/// Consumed by `core::enum_name` / `core::enum_value`; entry order is the
/// canonical round-trip order.
///
/// @note Spec `com/service-management`, requirement "Error vocabulary".
template <> struct EnumTraits<nexigen::com::Error> {
    /// @brief One value/name pair of the vocabulary table.
    struct Entry {
        nexigen::com::Error value; ///< Enumerator.
        std::string_view name;     ///< Canonical enumerator name.
    };
    /// @brief Canonical table; exactly one entry per enumerator.
    static constexpr std::array<Entry, 12> entries{{
        {nexigen::com::Error::Ok, "Ok"},
        {nexigen::com::Error::ServiceAlreadyExists, "ServiceAlreadyExists"},
        {nexigen::com::Error::ServiceNotFound, "ServiceNotFound"},
        {nexigen::com::Error::CreationFailed, "CreationFailed"},
        {nexigen::com::Error::ConnectionFailure, "ConnectionFailure"},
        {nexigen::com::Error::IncompatibleTypeLayout, "IncompatibleTypeLayout"},
        {nexigen::com::Error::OutOfSamples, "OutOfSamples"},
        {nexigen::com::Error::UnableToDeliver, "UnableToDeliver"},
        {nexigen::com::Error::Timeout, "Timeout"},
        {nexigen::com::Error::InvalidArgument, "InvalidArgument"},
        {nexigen::com::Error::Unknown, "Unknown"},
        {nexigen::com::Error::InvalidState, "InvalidState"},
    }};
};

} // namespace nexigen::core

namespace nexigen::com {

/// @brief Canonical name of an error.
///
/// @param error Error value to render; an out-of-range cast renders
///        `"Unknown"`.
/// @return The canonical enumerator name.
/// @note Mandate 9 (universal `to_string`); allocation-free and `constexpr`,
///       so it may be called on a hot path. Spec `com/service-management`,
///       requirement "Error vocabulary".
[[nodiscard]] constexpr std::string_view to_string(Error error) noexcept {
    return core::enum_name(error);
}

/// @brief Parse a canonical error name.
///
/// @param name Candidate canonical name, as produced by `to_string`.
/// @param out Receives the parsed value; left UNCHANGED when parsing fails.
/// @return `true` when `name` matched an enumerator, `false` otherwise.
/// @note Mandate 9; allocation-free and `constexpr`. Spec
///       `com/service-management`, requirement "Error vocabulary".
[[nodiscard]] constexpr bool from_string(std::string_view name, Error& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer: the value is exactly `to_string(error)`.
///
/// @param j Output JSON value, replaced by the canonical name `string`.
/// @param error Error to serialize.
/// @note Mandate 10 (universal JSON); allocates, so cold path only. Spec
///       `com/service-management`, requirement "Error vocabulary". Defined in
///       `src/com/pubsub/error.cpp`.
void to_json(nlohmann::json& j, const Error error);

/// @brief ADL JSON reader, strictly non-throwing under `JSON_NOEXCEPTION=1`.
///
/// @param j Input JSON value; a non-string or unknown name leaves `out`
///        unchanged.
/// @param out Receives the parsed error on success.
/// @note Mandate 10 (universal JSON) and spec `com/service-management`,
///       requirement "Error vocabulary": a hostile input must not throw and
///       must leave the target untouched. Defined in `src/com/pubsub/error.cpp`.
void from_json(const nlohmann::json& j, Error& out) noexcept;

} // namespace nexigen::com

namespace nexigen::com::detail {

/// @brief Map a semantic-string validation failure onto `com::Error`.
///
/// Invalid content and excessive length are both caller precondition
/// violations.
///
/// @param error Transport validation error.
/// @return `com::Error::InvalidArgument`.
/// @note Spec `com/service-management`, requirement "Error vocabulary".
[[nodiscard]] Error map_error(iox2::bb::SemanticStringError error) noexcept;

/// @brief Map a node-creation failure onto `com::Error`.
///
/// @param error Transport node-creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/service-management`, requirement "Error vocabulary".
[[nodiscard]] Error map_error(iox2::NodeCreationFailure error) noexcept;

/// @brief Map a publish-subscribe creation failure onto `com::Error`.
///
/// @param error Transport service-creation error.
/// @return `ServiceAlreadyExists` when the name is taken, otherwise
///         `CreationFailed`.
/// @note Spec `com/service-management`, requirement "Error vocabulary".
[[nodiscard]] Error map_error(iox2::PublishSubscribeCreateError error) noexcept;

/// @brief Map a publish-subscribe open-or-create failure onto `com::Error`.
///
/// @param error Transport open-or-create error.
/// @return `ServiceNotFound` when an open found nothing,
///         `IncompatibleTypeLayout` on a payload mismatch, otherwise
///         `CreationFailed`.
/// @note Spec `com/service-management`, requirement "Error vocabulary"; spec
///       `com/publish-subscribe`, requirement "Type-layout mismatch
///       detection".
[[nodiscard]] Error map_error(iox2::PublishSubscribeOpenOrCreateError error) noexcept;

/// @brief Map a publisher-creation failure onto `com::Error`.
///
/// @param error Transport publisher-creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/service-management`, requirement "Error vocabulary".
[[nodiscard]] Error map_error(iox2::PublisherCreateError error) noexcept;

/// @brief Map a subscriber-creation failure onto `com::Error`.
///
/// @param error Transport subscriber-creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/service-management`, requirement "Error vocabulary".
[[nodiscard]] Error map_error(iox2::SubscriberCreateError error) noexcept;

/// @brief Map a shared-memory loan failure onto `com::Error`.
///
/// Out-of-memory, too many loans, and over-size loans all mean the shared pool
/// could not grant a slot.
///
/// @param error Transport loan error.
/// @return `com::Error::OutOfSamples`.
/// @note Spec `com/publish-subscribe`, requirement "Zero-copy publication".
[[nodiscard]] Error map_error(iox2::LoanError error) noexcept;

/// @brief Map a publish-send failure onto `com::Error`.
///
/// @param error Transport send error.
/// @return `ConnectionFailure` for a broken or corrupted connection,
///         `OutOfSamples` for a loan failure, otherwise `Unknown`.
/// @note Spec `com/publish-subscribe`, requirement "Non-blocking overflow".
[[nodiscard]] Error map_error(iox2::SendError error) noexcept;

/// @brief Map a receive failure onto `com::Error`.
///
/// @param error Transport receive error.
/// @return `ConnectionFailure` when the connection cannot be established or
///         mapped, otherwise `Unknown`.
/// @note Spec `com/publish-subscribe`, requirement "Subscriber receive".
[[nodiscard]] Error map_error(iox2::ReceiveError error) noexcept;

/// @brief Map a request-response open-or-create failure onto `com::Error`.
///
/// @param error Transport open-or-create error.
/// @return `ServiceNotFound` when an open found nothing,
///         `IncompatibleTypeLayout` on a request/response type mismatch,
///         otherwise `CreationFailed`.
/// @note Spec `com/request-response`, requirement "Typed client and server".
[[nodiscard]] Error map_error(iox2::RequestResponseOpenOrCreateError error) noexcept;

/// @brief Map a server-creation failure onto `com::Error`.
///
/// @param error Transport server-creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/request-response`, requirement "Typed client and server".
[[nodiscard]] Error map_error(iox2::ServerCreateError error) noexcept;

/// @brief Map a client-creation failure onto `com::Error`.
///
/// @param error Transport client-creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/request-response`, requirement "Typed client and server".
[[nodiscard]] Error map_error(iox2::ClientCreateError error) noexcept;

/// @brief Map an event open-or-create failure onto `com::Error`.
///
/// @param error Transport open-or-create error.
/// @return `ServiceNotFound` when an open found nothing, otherwise
///         `CreationFailed`.
/// @note Spec `com/publish-subscribe`, requirement "Event notification on
///       publish".
[[nodiscard]] Error map_error(iox2::EventOpenOrCreateError error) noexcept;

/// @brief Map a notifier-creation failure onto `com::Error`.
///
/// @param error Transport notifier-creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/publish-subscribe`, requirement "Event notification on
///       publish".
[[nodiscard]] Error map_error(iox2::NotifierCreateError error) noexcept;

/// @brief Map a notification failure onto `com::Error`.
///
/// @param error Transport notify error.
/// @return `InvalidArgument` for an out-of-bounds event id, `Timeout` for a
///         missed deadline, otherwise `Unknown`.
/// @note Spec `com/publish-subscribe`, requirement "Event notification on
///       publish".
[[nodiscard]] Error map_error(iox2::NotifierNotifyError error) noexcept;

/// @brief Map a listener-creation failure onto `com::Error`.
///
/// @param error Transport listener-creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/publish-subscribe`, requirement "Event notification on
///       publish".
[[nodiscard]] Error map_error(iox2::ListenerCreateError error) noexcept;

/// @brief Map a listener-wait failure onto `com::Error`.
///
/// @param error Transport listener-wait error.
/// @return `com::Error::Unknown`; the transport exposes no finer distinction.
/// @note Spec `com/publish-subscribe`, requirement "Event notification on
///       publish".
[[nodiscard]] Error map_error(iox2::ListenerWaitError error) noexcept;

/// @brief Map a request-send failure onto `com::Error`.
///
/// @param error Transport request-send error.
/// @return `OutOfSamples` when too many requests are active,
///         `ConnectionFailure` for a broken or corrupted connection, otherwise
///         `Unknown`.
/// @note Spec `com/request-response`, requirement "Asynchronous pending
///       responses".
[[nodiscard]] Error map_error(iox2::RequestSendError error) noexcept;

/// @brief Map a blackboard-creation failure onto `com::Error`.
///
/// @param error Transport blackboard-creation error.
/// @return `ServiceAlreadyExists` when the name is taken, otherwise
///         `CreationFailed`.
/// @note Spec `com/field`, requirement "Field get-set-notify".
[[nodiscard]] Error map_error(iox2::BlackboardCreateError error) noexcept;

/// @brief Map a blackboard-open failure onto `com::Error`.
///
/// @param error Transport blackboard-open error.
/// @return `ServiceNotFound` when nothing exists, `IncompatibleTypeLayout` for
///         mismatched keys, otherwise `CreationFailed`.
/// @note Spec `com/field`, requirement "Last value on connect".
[[nodiscard]] Error map_error(iox2::BlackboardOpenError error) noexcept;

/// @brief Map a writer-creation failure onto `com::Error`.
///
/// @param error Transport writer-creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/field`, requirement "Field is owned by one writer".
[[nodiscard]] Error map_error(iox2::WriterCreateError error) noexcept;

/// @brief Map a reader-creation failure onto `com::Error`.
///
/// @param error Transport reader-creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/field`, requirement "Field is owned by one writer".
[[nodiscard]] Error map_error(iox2::ReaderCreateError error) noexcept;

/// @brief Map a mutable-entry-handle failure onto `com::Error`.
///
/// @param error Transport entry-handle error.
/// @return `InvalidArgument` when the entry is missing or already handled,
///         otherwise `Unknown`.
/// @note Spec `com/field`, requirement "Field get-set-notify".
[[nodiscard]] Error map_error(iox2::EntryHandleMutError error) noexcept;

/// @brief Map a const-entry-handle failure onto `com::Error`.
///
/// @param error Transport entry-handle error.
/// @return `InvalidArgument` when the entry is missing, otherwise `Unknown`.
/// @note Spec `com/field`, requirement "Last value on connect".
[[nodiscard]] Error map_error(iox2::EntryHandleError error) noexcept;

/// @brief Map a wait-set creation failure onto `com::Error`.
///
/// @param error Transport wait-set creation error.
/// @return `com::Error::CreationFailed`.
/// @note Spec `com/waitset`, requirement "Multiplexed blocking wait".
[[nodiscard]] Error map_error(iox2::WaitSetCreateError error) noexcept;

/// @brief Map a wait-set attachment failure onto `com::Error`.
///
/// @param error Transport attachment error.
/// @return `OutOfSamples` when capacity is exhausted, `InvalidArgument` when
///         the source is already attached, otherwise `CreationFailed`.
/// @note Spec `com/waitset`, requirement "Attachment lifecycle".
[[nodiscard]] Error map_error(iox2::WaitSetAttachmentError error) noexcept;

/// @brief Map a wait-set run failure onto `com::Error`.
///
/// Signal-driven termination and interrupts map to `Ok` because they are
/// normal stops, not failures (design D3); the wait entry points treat that as
/// an empty success.
///
/// @param error Transport run error.
/// @return `InvalidArgument` when nothing is attached, `CreationFailed` on
///         insufficient permissions, `Ok` for termination/interrupt, otherwise
///         `Unknown`.
/// @note Spec `com/waitset`, requirement "Multiplexed blocking wait": an empty
///       wait set returns promptly instead of blocking or spinning.
[[nodiscard]] Error map_error(iox2::WaitSetRunError error) noexcept;

} // namespace nexigen::com::detail
