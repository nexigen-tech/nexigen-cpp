// nexigen::tools::probe — local IPC service (endpoint + dispatcher + collectors).
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <nexigen/core/result.hpp>

#include "nexigen/tools/probe/probe_config.hpp"
#include "nexigen/tools/probe/probe_health.hpp"
#include "nexigen/tools/probe/probe_latest_values.hpp"
#include "nexigen/tools/probe/probe_platform.hpp"
#include "nexigen/tools/probe/probe_queue.hpp"
#include "nexigen/tools/probe/probe_client_registry.hpp"
#include "nexigen/tools/probe/protocol/probe_frame_header.hpp"
#include "nexigen/tools/probe/protocol/probe_request.hpp"

namespace nexigen::tools::probe {

/// @brief Live probe service owning endpoint, dispatcher, collectors and queues.
class ProbeService {
public:
    /// @brief Construct an uninitialized service.
    ProbeService();
    /// @brief Stop threads and release all resources.
    ~ProbeService();
    ProbeService(const ProbeService&) = delete;
    ProbeService& operator=(const ProbeService&) = delete;

    /// @brief Allocate bounded rings/queues/cache, resolve selectors, load
    ///        collectors, and prepare the restricted local endpoint.
    /// @param config Validated probe configuration.
    /// @param platform Read-only syscall facade.
    /// @param health Health registry updated by the service.
    /// @param stop Shared stop flag.
    /// @return `Ok` or diagnostic (no listener left on failure).
    [[nodiscard]] nexigen::core::Result<void, std::string> initialize(const ProbeConfig& config,
                                                                      ProbePlatform& platform,
                                                                      ProbeHealthRegistry& health,
                                                                      std::atomic<bool>& stop);

    /// @brief Apply the main placement and start dispatcher/endpoint/source threads.
    /// @return `Ok` or required placement/thread failure.
    [[nodiscard]] nexigen::core::Result<void, std::string> start();

    /// @brief Request stop and join all threads, unlink own socket and zero tokens.
    void stop_and_join() noexcept;

    /// @brief Publish resource limit status before startup.
    /// @param status Effective resource limit status.
    void set_resource_status(const protocol::ProbeResourceLimitsStatus& status) noexcept;

    /// @brief Whether a prepared listening endpoint exists.
    [[nodiscard]] bool endpoint_ready() const noexcept;
    /// @brief Configured socket path.
    [[nodiscard]] const std::string& socket_path() const noexcept;
    /// @brief Unresolved selector diagnostics collected during initialization.
    [[nodiscard]] const std::string& selector_diagnostics() const noexcept;

    /// @brief Latest-values cache accessor (tests/inspection).
    [[nodiscard]] ProbeLatestValues& latest_values() noexcept;
    /// @brief Client registry accessor.
    [[nodiscard]] ProbeClientRegistry& clients() noexcept;
    /// @brief Per-session outbound queue accessor.
    [[nodiscard]] ProbeClientQueue* client_queue(std::size_t session_index) noexcept;

    /// @brief Inject a sample through the dispatcher path (tests).
    /// @param event Sample event.
    void inject_sample_for_test(const ProbeSampleEvent& event) noexcept;
    /// @brief Push one sample into an enabled source ring (tests).
    /// @param source_index Source index 0..4.
    /// @param event Sample event.
    /// @return `true` when stored; `false` when dropped/full/invalid.
    bool test_push_source_ring(std::size_t source_index, const ProbeSampleEvent& event) noexcept;
    /// @brief Process one dispatcher pass (tests).
    void dispatch_once_for_test() noexcept;
    /// @brief Handle one request for a test session (tests).
    /// @param session_index Session slot.
    /// @param request Request to handle.
    void test_handle_request(std::size_t session_index, const protocol::ProbeRequest& request);
    /// @brief Allocate a test session slot with an empty outbound queue.
    /// @param client_id Client id.
    /// @return Session index or `-1` when full.
    int test_add_client(const char* client_id) noexcept;
    /// @brief Pop one queued frame from a test session queue (tests).
    /// @param session_index Session slot.
    /// @param header Decoded frame header.
    /// @param payload Destination payload vector (resized to payload size).
    /// @return `true` when a frame was popped.
    bool test_pop_frame(std::size_t session_index, protocol::ProbeFrameHeader& header,
                        std::vector<std::uint8_t>& payload) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace nexigen::tools::probe
