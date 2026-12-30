#pragma once
// Тесты nexigen::com — харнес как в остальных модулях (NX_CHECK + run_suite,
// zero-dependency). Сборка только при NEXIGEN_ENABLE_COM=ON.
//
// Наборы: error (словарь com::Error), service_name, node, message_concept.
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <format>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/com/pubsub/callback_progression.hpp>
#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/concepts/message_concept.hpp>
#include <nexigen/com/event/event_consumer_stats.hpp>
#include <nexigen/com/event/event_header.hpp>
#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/event/event_producer_stats.hpp>
#include <nexigen/com/event/i_event_consumer.hpp>
#include <nexigen/com/event/event_consumer.hpp>
#include <nexigen/com/e2e/e2e_client.hpp>
#include <nexigen/com/e2e/e2e_codec.hpp>
#include <nexigen/com/e2e/e2e_config.hpp>
#include <nexigen/com/e2e/e2e_message.hpp>
#include <nexigen/com/e2e/e2e_profile.hpp>
#include <nexigen/com/e2e/e2e_publisher.hpp>
#include <nexigen/com/e2e/e2e_receiver.hpp>
#include <nexigen/com/e2e/e2e_server.hpp>
#include <nexigen/com/e2e/e2e_state.hpp>
#include <nexigen/com/e2e/e2e_status.hpp>
#include <nexigen/com/e2e/e2e_subscriber.hpp>
#include <nexigen/com/pubsub/channel_config.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/com/pubsub/hardware_metadata.hpp>
#include <nexigen/com/pubsub/loss_info.hpp>
#include <nexigen/com/pubsub/loss_reason.hpp>
#include <nexigen/com/pubsub/publish_outcome.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/wait_outcome.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/event/event_channel.hpp>
#include <nexigen/com/event/event_id.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/pending_response.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/raw_subscriber.hpp>
#include <nexigen/com/pubsub/sample.hpp>
#include <nexigen/com/pubsub/sample_mut.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/service_manifest.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/schema/schema_announcer.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/schema/schema_publisher.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/video/video_frame.hpp>
#include <nexigen/com/video/video_stream_config.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/variable_publisher.hpp>
#include <nexigen/com/pubsub/variable_sample.hpp>
#include <nexigen/com/pubsub/variable_sample_mut.hpp>
#include <nexigen/com/pubsub/variable_subscriber.hpp>
#include <nexigen/com/pubsub/wait_set_attachment_id.hpp>
#include <nexigen/com/pubsub/wait_set_guard.hpp>

#include "../support/com_raw_test_support.hpp"
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/core/null_meter.hpp>
#include <nexigen/core/concepts/meter_concept.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace com = nexigen::com;

extern std::atomic<bool> g_count_allocations;
extern std::atomic<std::size_t> g_allocation_count;
extern int g_checks;
extern int g_failures;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void run_suite(const char* name, void (*body)());

struct PodPayload {
    std::int32_t x;
    std::int32_t y;
    double funky;
};

struct NonPodPayload {
    std::string name;
    virtual ~NonPodPayload() = default;
};

struct MethodRequest {
    std::int32_t id;
};

struct MethodResponse {
    std::int32_t value;
};

/// Same size/alignment family as PodPayload but a distinct type name — the
/// iceoryx2 contract check must reject cross-type connections.
struct OtherPayload {
    std::int64_t a;
    std::int64_t b;
    double c;
};

/// Custom header for the trace-propagation round-trip test.
struct TestHeader {
    std::uint64_t value;
    std::uint32_t seq;
};

template <class S, class = void> struct has_user_header : std::false_type {};
template <class S>
struct has_user_header<S, std::void_t<decltype(std::declval<const S&>().user_header())>>
    : std::true_type {};

// @scenario com/publish-subscribe#Non-telemetry services keep the default header
static_assert(!has_user_header<com::Sample<int>>::value,
              "user_header() must be hidden when H = void");
static_assert(has_user_header<com::Sample<int, TestHeader>>::value,
              "user_header() must exist when H is a custom header");
