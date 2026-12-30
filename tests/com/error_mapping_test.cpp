// nexigen::com tests — the complete iox2 error → com::Error mapping table
// (change quality-9-5, branch depth).
//
// The mapper is cold-path vocabulary, but every switch arm is a documented
// contract: an unexercised arm is an untested promise about what a caller sees
// when a transport call fails.
#include <iox2/iceoryx2.hpp>
#include <type_traits>
#include <bit>
#include <cstdint>
#include <cstdio>

#include <nexigen/com/pubsub/error.hpp>
#include "../../src/com/backend/iceoryx2/error_mapping.hpp"

namespace detail = nexigen::com::detail;
namespace com = nexigen::com;

namespace {

int g_checks = 0;
int g_failures = 0;

#define CHECK_MAP(expression, expected)                                                            \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if ((expression) != (expected)) {                                                          \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s != %s\n", __FILE__, __LINE__, #expression,        \
                         #expected);                                                               \
        }                                                                                          \
    } while (false)

} // namespace

int main() {
    CHECK_MAP(detail::map_error(iox2::bb::SemanticStringError::InvalidContent),
              com::Error::InvalidArgument);
    CHECK_MAP(detail::map_error(iox2::bb::SemanticStringError::ExceedsMaximumLength),
              com::Error::InvalidArgument);

    CHECK_MAP(detail::map_error(static_cast<iox2::NodeCreationFailure>(0)),
              com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(iox2::PublishSubscribeCreateError::AlreadyExists),
              com::Error::ServiceAlreadyExists);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::PublishSubscribeCreateError>(
                  static_cast<std::underlying_type_t<iox2::PublishSubscribeCreateError>>(200))),
              com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(iox2::PublishSubscribeOpenOrCreateError::OpenDoesNotExist),
              com::Error::ServiceNotFound);
    CHECK_MAP(detail::map_error(iox2::PublishSubscribeOpenOrCreateError::OpenIncompatibleTypes),
              com::Error::IncompatibleTypeLayout);
    CHECK_MAP(
        detail::map_error(std::bit_cast<iox2::PublishSubscribeOpenOrCreateError>(
            static_cast<std::underlying_type_t<iox2::PublishSubscribeOpenOrCreateError>>(200))),
        com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(static_cast<iox2::PublisherCreateError>(0)),
              com::Error::CreationFailed);
    CHECK_MAP(detail::map_error(static_cast<iox2::SubscriberCreateError>(0)),
              com::Error::CreationFailed);
    CHECK_MAP(detail::map_error(static_cast<iox2::LoanError>(0)), com::Error::OutOfSamples);

    CHECK_MAP(detail::map_error(iox2::SendError::ConnectionBrokenSinceSenderNoLongerExists),
              com::Error::ConnectionFailure);
    CHECK_MAP(detail::map_error(iox2::SendError::ConnectionCorrupted),
              com::Error::ConnectionFailure);
    CHECK_MAP(detail::map_error(iox2::SendError::LoanErrorOutOfMemory), com::Error::OutOfSamples);
    CHECK_MAP(detail::map_error(iox2::SendError::LoanErrorExceedsMaxLoans),
              com::Error::OutOfSamples);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::SendError>(
                  static_cast<std::underlying_type_t<iox2::SendError>>(200))),
              com::Error::Unknown);

    CHECK_MAP(detail::map_error(iox2::ReceiveError::FailedToEstablishConnection),
              com::Error::ConnectionFailure);
    CHECK_MAP(detail::map_error(iox2::ReceiveError::UnableToMapSendersDataSegment),
              com::Error::ConnectionFailure);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::ReceiveError>(
                  static_cast<std::underlying_type_t<iox2::ReceiveError>>(200))),
              com::Error::Unknown);

    CHECK_MAP(detail::map_error(iox2::RequestResponseOpenOrCreateError::OpenDoesNotExist),
              com::Error::ServiceNotFound);
    CHECK_MAP(detail::map_error(
                  iox2::RequestResponseOpenOrCreateError::OpenIncompatibleRequestOrResponseType),
              com::Error::IncompatibleTypeLayout);
    CHECK_MAP(
        detail::map_error(std::bit_cast<iox2::RequestResponseOpenOrCreateError>(
            static_cast<std::underlying_type_t<iox2::RequestResponseOpenOrCreateError>>(200))),
        com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(static_cast<iox2::ServerCreateError>(0)),
              com::Error::CreationFailed);
    CHECK_MAP(detail::map_error(static_cast<iox2::ClientCreateError>(0)),
              com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(iox2::EventOpenOrCreateError::OpenDoesNotExist),
              com::Error::ServiceNotFound);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::EventOpenOrCreateError>(
                  static_cast<std::underlying_type_t<iox2::EventOpenOrCreateError>>(200))),
              com::Error::CreationFailed);
    CHECK_MAP(detail::map_error(static_cast<iox2::NotifierCreateError>(0)),
              com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(iox2::NotifierNotifyError::EventIdOutOfBounds),
              com::Error::InvalidArgument);
    CHECK_MAP(detail::map_error(iox2::NotifierNotifyError::MissedDeadline), com::Error::Timeout);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::NotifierNotifyError>(
                  static_cast<std::underlying_type_t<iox2::NotifierNotifyError>>(200))),
              com::Error::Unknown);

    CHECK_MAP(detail::map_error(iox2::RequestSendError::ExceedsMaxActiveRequests),
              com::Error::OutOfSamples);
    CHECK_MAP(detail::map_error(iox2::RequestSendError::ConnectionBrokenSinceSenderNoLongerExists),
              com::Error::ConnectionFailure);
    CHECK_MAP(detail::map_error(iox2::RequestSendError::ConnectionCorrupted),
              com::Error::ConnectionFailure);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::RequestSendError>(
                  static_cast<std::underlying_type_t<iox2::RequestSendError>>(200))),
              com::Error::Unknown);

    CHECK_MAP(detail::map_error(iox2::BlackboardCreateError::AlreadyExists),
              com::Error::ServiceAlreadyExists);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::BlackboardCreateError>(
                  static_cast<std::underlying_type_t<iox2::BlackboardCreateError>>(200))),
              com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(iox2::BlackboardOpenError::DoesNotExist),
              com::Error::ServiceNotFound);
    CHECK_MAP(detail::map_error(iox2::BlackboardOpenError::IncompatibleKeys),
              com::Error::IncompatibleTypeLayout);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::BlackboardOpenError>(
                  static_cast<std::underlying_type_t<iox2::BlackboardOpenError>>(200))),
              com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(static_cast<iox2::WriterCreateError>(0)),
              com::Error::CreationFailed);
    CHECK_MAP(detail::map_error(static_cast<iox2::ReaderCreateError>(0)),
              com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(iox2::EntryHandleMutError::EntryDoesNotExist),
              com::Error::InvalidArgument);
    CHECK_MAP(detail::map_error(iox2::EntryHandleMutError::HandleAlreadyExists),
              com::Error::InvalidArgument);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::EntryHandleMutError>(
                  static_cast<std::underlying_type_t<iox2::EntryHandleMutError>>(200))),
              com::Error::Unknown);
    CHECK_MAP(detail::map_error(iox2::EntryHandleError::EntryDoesNotExist),
              com::Error::InvalidArgument);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::EntryHandleError>(
                  static_cast<std::underlying_type_t<iox2::EntryHandleError>>(200))),
              com::Error::Unknown);

    CHECK_MAP(detail::map_error(static_cast<iox2::WaitSetCreateError>(0)),
              com::Error::CreationFailed);
    CHECK_MAP(detail::map_error(iox2::WaitSetAttachmentError::InsufficientCapacity),
              com::Error::OutOfSamples);
    CHECK_MAP(detail::map_error(iox2::WaitSetAttachmentError::AlreadyAttached),
              com::Error::InvalidArgument);
    CHECK_MAP(detail::map_error(iox2::WaitSetAttachmentError::InternalError),
              com::Error::CreationFailed);
    CHECK_MAP(detail::map_error(iox2::WaitSetAttachmentError::InsufficientResources),
              com::Error::CreationFailed);

    CHECK_MAP(detail::map_error(iox2::WaitSetRunError::NoAttachments), com::Error::InvalidArgument);
    CHECK_MAP(detail::map_error(iox2::WaitSetRunError::InsufficientPermissions),
              com::Error::CreationFailed);
    CHECK_MAP(detail::map_error(iox2::WaitSetRunError::InternalError), com::Error::Unknown);
    CHECK_MAP(detail::map_error(iox2::WaitSetRunError::TerminationRequest), com::Error::Ok);
    CHECK_MAP(detail::map_error(iox2::WaitSetRunError::Interrupt), com::Error::Ok);
    CHECK_MAP(detail::map_error(std::bit_cast<iox2::WaitSetRunError>(
                  static_cast<std::underlying_type_t<iox2::WaitSetRunError>>(200))),
              com::Error::Unknown);

    CHECK_MAP(detail::map_error(static_cast<iox2::ListenerCreateError>(0)),
              com::Error::CreationFailed);
    CHECK_MAP(detail::map_error(static_cast<iox2::ListenerWaitError>(0)), com::Error::Unknown);

    std::printf("nexigen_error_mapping_tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
