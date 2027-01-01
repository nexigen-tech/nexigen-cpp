// Тесты nexigen::logging::ComLogger (change add-iceoryx2-logger).
// Сборка только при NEXIGEN_ENABLE_COM=ON (зависимость от nexigen::com).
//
// Самодостаточный харнес (NX_CHECK + run_suite), как tests/com/com_test_support.hpp:
// без override operator new — iceoryx2 (Rust через FFI) аллоцирует через
// системный malloc, а не C++ operator new, так что arena-счётчик логирования
// здесь не применим.
#include <atomic>
#include "../support/logging_config_drafts.hpp"
#include "../support/config_constructors.hpp"
#include "../support/com_config_drafts.hpp"
#include <chrono>
#include <concepts>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

#include <unistd.h>

#include <nexigen/com/event/event.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/pubsub/sample.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/transport_header.hpp>
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/concepts/logger_concept.hpp>
#include <nexigen/logging/com_sink.hpp>
#include <nexigen/logging/producer.hpp>
#include <nexigen/logging/com_logger.hpp>
#include <nexigen/logging/log_service_options.hpp>
#include <nexigen/com/telemetry_spool.hpp>
#include <nexigen/logging/log_frame.hpp>
#include <nexigen/logging/log_service_options.hpp>

#include "log_shape_test_support.hpp"

namespace logging = nexigen::logging;
namespace com = nexigen::com;
namespace core = nexigen::core;

namespace {

static_assert(logging::concepts::Logger<logging::ComLogger<>>,
              "ComLogger must satisfy the Logger contract (pinned in the COM test)");
static_assert(logging::concepts::QuiescableLogger<logging::ComLogger<>>,
              "ComLogger must satisfy the quiescence contract");

/// @brief A logger exposing the uniform explicit-config initializer.
template <class Logger>
concept HasExplicitConfigInitializer =
    requires(Logger& logger, const typename Logger::Config& cfg) {
        { logger.initialize(cfg) } -> std::same_as<core::Status>;
    };
static_assert(HasExplicitConfigInitializer<logging::ComLogger<>>,
              "ComLogger must accept an explicit Config");

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void run_suite(const char* name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-22s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

template <class Logger> void wait_writer_started(Logger& logger) {
    for (int i = 0; i < 5000 && !logger.writer_started(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void fill_service_name(char (&dst)[512], std::size_t& len, std::string_view name) {
    std::memcpy(dst, name.data(), name.size());
    len = name.size();
}

std::string unique_service(const char* prefix) {
    return std::string(prefix) + std::to_string(static_cast<long long>(::getpid()));
}

bool init_logger(logging::ComLogger<>& logger, const std::string& service, const char* app) {
    logging::ComLogDraft cfg;
    cfg.service_name = service;
    auto id = nexigen::core::AppId::create(app);
    if (!id.has_value()) {
        return false;
    }
    cfg.app_id = *id;
    if (!logger.initialize(cfg).has_value()) {
        return false;
    }
    wait_writer_started(logger);
    return logger.writer_started();
}

logging::LogFrame make_frame(const char* app, std::uint64_t stamp, std::string_view message) {
    logging::LogFrame frame{};
    frame.timestamp_ns = stamp;
    const std::size_t app_len =
        std::strlen(app) < sizeof(frame.app_id) ? std::strlen(app) : sizeof(frame.app_id);
    std::memcpy(frame.app_id, app, app_len);
    frame.log_level = core::LogLevel::Info;
    const std::size_t msg_len =
        message.size() < sizeof(frame.payload) ? message.size() : sizeof(frame.payload);
    std::memcpy(frame.payload, message.data(), msg_len);
    frame.payload_size = static_cast<std::uint16_t>(msg_len);
    frame.pid = static_cast<std::uint32_t>(::getpid());
    frame.version = logging::LogFrame::format_version;
    return frame;
}

bool send_frame(com::Publisher<logging::LogFrame, com::TransportHeader>& publisher,
                const logging::LogFrame& frame, std::uint64_t sequence) {
    com::TransportHeader header{};
    std::memcpy(header.app_id, frame.app_id, sizeof(header.app_id));
    header.pid = frame.pid;
    header.publisher_id = 1U;
    header.sequence = sequence;
    return publisher.send_copy(frame, header).has_value();
}

// --- LogFrame layout (task 1.1/1.2, spec "Frame layout is fixed") ---
void test_log_frame() {
    // @scenario logging/com-logger#Frame layout is fixed and pointer-free
    static_assert(sizeof(logging::LogFrame) == 256);
    static_assert(alignof(logging::LogFrame) == 64);
    static_assert(std::is_trivially_copyable_v<logging::LogFrame>);
    NX_CHECK(true);

    logging::LogFrame frame;
    frame.timestamp_ns = 12345;
    frame.app_id[0] = 'L';
    frame.app_id[1] = 'O';
    frame.app_id[2] = 'G';
    frame.app_id[3] = 'D';
    frame.thread_id = 7;
    frame.dropped_counter = 3;
    frame.payload_size = 5;
    frame.log_level = core::LogLevel::Error;
    std::memcpy(frame.payload, "hello", 5);

    NX_CHECK(frame.app_id_text() == "LOGD");
    NX_CHECK(frame.payload_text() == "hello");
    NX_CHECK(frame.version == logging::LogFrame::format_version);
    static_assert(sizeof(frame.payload) == 211U);

    logging::LogFrame full{};
    std::memcpy(full.app_id, "ABCDEFGHIJKLMNOP", 16U);
    // @scenario logging/com-logger#Sixteen-byte identifier travels whole
    NX_CHECK(full.app_id_text() == "ABCDEFGHIJKLMNOP");
    nlohmann::json full_json;
    logging::to_json(full_json, full);
    logging::LogFrame full_back;
    logging::from_json(full_json, full_back);
    NX_CHECK(full_back.app_id_text() == "ABCDEFGHIJKLMNOP");

    nlohmann::json j;
    logging::to_json(j, frame);
    logging::LogFrame back;
    logging::from_json(j, back);
    NX_CHECK(back.timestamp_ns == 12345);
    NX_CHECK(back.thread_id == 7);
    NX_CHECK(back.dropped_counter == 3);
    NX_CHECK(back.log_level == core::LogLevel::Error);
    NX_CHECK(back.app_id_text() == "LOGD");
    NX_CHECK(back.payload_text() == "hello");

    // hostile JSON leaves the target unchanged
    logging::from_json(nlohmann::json::array(), back);
    NX_CHECK(back.timestamp_ns == 12345);
    NX_CHECK(back.thread_id == 7);

    const std::string text = frame.to_string();
    NX_CHECK(text.find("LogFrame") != std::string::npos);
    NX_CHECK(std::format("{}", frame) == text);
}

// --- Shared log-service options (change fix-log-subscriber-capacity) ---
void test_log_service_options() {
    static_assert(logging::log_service_options().max_subscribers == 4U);
    static_assert(logging::log_service_options().max_publishers == 64U);
    static_assert(logging::log_service_options().max_nodes == 64U);
    static_assert(logging::log_service_options().subscriber_max_buffer_size == 16384U);
    static_assert(logging::log_service_options().history_size == 4U);
    static_assert(logging::log_service_options().enable_safe_overflow);

    const com::PublishSubscribeOptions options = logging::log_service_options();
    NX_CHECK(options.max_subscribers == logging::kLogServiceMaxSubscribers);
    NX_CHECK(options.max_publishers == logging::kLogServiceMaxPublishers);
    NX_CHECK(options.max_nodes == logging::kLogServiceMaxNodes);
    NX_CHECK(options.subscriber_max_buffer_size == logging::kLogServiceBufferDepth);
    NX_CHECK(options.history_size == logging::kLogServiceHistoryDepth);
    NX_CHECK(options.enable_safe_overflow == logging::kLogServiceSafeOverflow);
    NX_CHECK(options.subscriber_buffer_size == 0U);
    NX_CHECK(options.subscriber_history_request == 0U);
}

// --- The created service carries the shared capacity shape ---
void test_service_shape() {
    const std::string service = unique_service("Nexigen/Test/LogShape");
    logging::ComLogger<> logger;
    logging::ComLogDraft cfg;
    cfg.service_name = service;
    cfg.app_id = nexigen::core::AppId::from_literal("SHP");
    NX_CHECK(logger.initialize(cfg).has_value());
    NX_CHECK(logger.startup_diagnostic().empty());
    NX_CHECK(logger.skipped_records() == 0U); // transport sink tracks no skips
    NX_CHECK(logger.to_string().find("skipped=0") != std::string::npos);
    NX_CHECK(logger.to_string().find("startup=") == std::string::npos);
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    std::optional<logging::test_support::ServiceShape> shape;
    for (int i = 0; i < 100 && !shape.has_value(); ++i) {
        shape = logging::test_support::query_service_shape(service, *node);
        if (!shape.has_value()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(shape.has_value());
    if (shape.has_value()) {
        // @scenario logging/com-logger#Publisher installs the shared service shape
        NX_CHECK(shape->max_subscribers == logging::kLogServiceMaxSubscribers);
        NX_CHECK(shape->max_publishers == logging::kLogServiceMaxPublishers);
        NX_CHECK(shape->max_nodes == logging::kLogServiceMaxNodes);
        NX_CHECK(shape->buffer_depth == logging::kLogServiceBufferDepth);
        NX_CHECK(shape->history == logging::kLogServiceHistoryDepth);
        NX_CHECK(shape->safe_overflow == logging::kLogServiceSafeOverflow);
    }
    NX_CHECK(logger.quiesce().has_value());
}

// --- Config capacity is pinned to the shared contract ---
void test_config_capacity() {
    logging::ComLogDraft cfg;
    NX_CHECK(cfg.max_subscribers == 4U);
    NX_CHECK(cfg.history_size == 4U);

    const nlohmann::json json = cfg;
    logging::ComLogDraft back{};
    logging::from_json(json, back);
    NX_CHECK(back.max_subscribers == 4U);
    NX_CHECK(back.history_size == 4U);
    NX_CHECK(cfg.to_string().find("subscribers=4") != std::string::npos);
    NX_CHECK(std::format("{}", cfg) == cfg.to_string());

    cfg.service_name = unique_service("Nexigen/Test/LogCfg");
    cfg.max_subscribers = 16U;
    std::string_view field{};
    const auto status = cfg.build(&field);
    // @scenario logging/com-logger#Diverging capacity is rejected
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(field == "max_subscribers");

    logging::ComLogDraft history_cfg;
    history_cfg.service_name = unique_service("Nexigen/Test/LogHist");
    history_cfg.history_size = 8U;
    const auto history_status = history_cfg.build(&field);
    NX_CHECK(!history_status.has_value());
    if (!history_status.has_value()) {
        NX_CHECK(history_status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(field == "history_size");

    // The public ThreadSpec setters reject an incoherent policy/priority pair,
    // so the empty and oversized service-name cases cover the reachable
    // precondition violations; worker_spec.validate() stays as defence in depth.
    logging::ComLogDraft empty_cfg;
    empty_cfg.service_name.clear();
    const auto empty_status = empty_cfg.build(&field);
    NX_CHECK(!empty_status.has_value());
    if (!empty_status.has_value()) {
        NX_CHECK(empty_status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(field == "service_name");

    logging::ComLogDraft oversized_cfg;
    oversized_cfg.service_name = std::string(512U, 'x');
    const auto oversized_status = oversized_cfg.build(&field);
    NX_CHECK(!oversized_status.has_value());
    if (!oversized_status.has_value()) {
        NX_CHECK(oversized_status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(field == "service_name");
}

// --- An existing service with an old shape is rejected with both shapes named ---
void test_incompatible_service() {
    const std::string service = unique_service("Nexigen/Test/LogShapeOld");
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }

    com::PublishSubscribeOptions old{};
    old.max_subscribers = 8U;
    old.max_publishers = 2U;
    old.max_nodes = 20U;
    old.subscriber_max_buffer_size = 2U;
    old.history_size = 0U;
    old.enable_safe_overflow = false;
    auto publisher =
        com::Publisher<logging::LogFrame, com::TransportHeader>::create(*node, *name, old);
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }

    logging::ComLogger<> logger;
    logging::ComLogDraft cfg;
    cfg.service_name = service;
    cfg.app_id = nexigen::core::AppId::from_literal("OLD");
    const core::Status status = logger.initialize(cfg);
    // @scenario logging/com-logger#Existing incompatible service is rejected
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == core::ErrorCode::SystemError);
    }
    NX_CHECK(!logger.writer_started());
    // @scenario logging/logger-concept#COM shape mismatch keeps its dynamic text
    NX_CHECK(logger.startup_diagnostic().find("buffer_depth=2") != std::string_view::npos);
    NX_CHECK(logger.startup_diagnostic().find("buffer_depth=16384") != std::string_view::npos);
    NX_CHECK(logger.startup_diagnostic().find("max_publishers=2") != std::string_view::npos);
    NX_CHECK(logger.to_string().find("startup=log service") != std::string::npos);
}

/// Drain three frames from one subscriber and check that all three
/// applications are represented.
bool receives_three_logs(com::Subscriber<logging::LogFrame, com::TransportHeader>& sub) {
    bool saw_one = false;
    bool saw_two = false;
    bool saw_three = false;
    int received = 0;
    for (int attempt = 0; attempt < 2000 && received < 3; ++attempt) {
        auto got = sub.receive();
        if (!got.has_value()) {
            return false;
        }
        if (!got->has_value()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        const std::string_view app = (*got)->payload().app_id_text();
        saw_one = saw_one || app == "A1";
        saw_two = saw_two || app == "A2";
        saw_three = saw_three || app == "A3";
        ++received;
    }
    return received == 3 && saw_one && saw_two && saw_three;
}

// --- Three logging applications and three subscribers share one service ---
void test_three_publishers() {
    const std::string service = unique_service("Nexigen/Test/LogThree");
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto sub1 = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(sub1.has_value());
    if (!sub1.has_value()) {
        return;
    }
    auto sub2 = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(sub2.has_value());
    if (!sub2.has_value()) {
        return;
    }
    auto sub3 = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(sub3.has_value());
    if (!sub3.has_value()) {
        return;
    }

    logging::ComLogger<> first;
    logging::ComLogger<> second;
    logging::ComLogger<> third;
    NX_CHECK(init_logger(first, service, "A1"));
    NX_CHECK(init_logger(second, service, "A2"));
    NX_CHECK(init_logger(third, service, "A3"));

    first.info("from one");
    second.info("from two");
    third.info("from three");
    NX_CHECK(first.flush().has_value());
    NX_CHECK(second.flush().has_value());
    NX_CHECK(third.flush().has_value());

    // @scenario logging/com-logger#A third logging application connects
    NX_CHECK(receives_three_logs(*sub1));
    NX_CHECK(receives_three_logs(*sub2));
    NX_CHECK(receives_three_logs(*sub3));
}

// --- A full 16 384-frame burst fits the shared subscriber depth ---
void test_burst_no_loss() {
    constexpr std::uint64_t kDepth = logging::kLogServiceBufferDepth;
    const std::string service = unique_service("Nexigen/Test/LogBurst");
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto publisher = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto sub = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(sub.has_value());
    if (!sub.has_value()) {
        return;
    }

    bool all_sent = true;
    for (std::uint64_t sequence = 1; sequence <= kDepth; ++sequence) {
        if (!send_frame(*publisher, make_frame("BRST", sequence, "burst"), sequence)) {
            all_sent = false;
        }
    }
    NX_CHECK(all_sent);

    std::uint64_t received = 0;
    bool no_gap = true;
    for (int attempt = 0; attempt < 100000 && received < kDepth; ++attempt) {
        auto got = sub->receive();
        if (!got.has_value()) {
            NX_CHECK(false);
            break;
        }
        if (!got->has_value()) {
            break;
        }
        no_gap = no_gap && ((*got)->lost_before() == 0U);
        ++received;
    }
    NX_CHECK(received == kDepth);
    NX_CHECK(no_gap);
}

// --- Overflow evicts the oldest frames and reports the sequence gap ---
void test_overflow_gap() {
    constexpr std::uint64_t kDepth = logging::kLogServiceBufferDepth;
    constexpr std::uint64_t kAfterBaseline = 20000U;
    const std::string service = unique_service("Nexigen/Test/LogOverflow");
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto publisher = com::Publisher<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(publisher.has_value());
    if (!publisher.has_value()) {
        return;
    }
    auto sub = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(sub.has_value());
    if (!sub.has_value()) {
        return;
    }

    // Establish the per-publisher sequence baseline. The sample is released
    // before the burst: the subscriber may hold at most two samples at once.
    {
        NX_CHECK(send_frame(*publisher, make_frame("OVFL", 0U, "baseline"), 1U));
        auto baseline = sub->receive();
        NX_CHECK(baseline.has_value());
        NX_CHECK(baseline.has_value() && baseline->has_value());
    }

    bool all_sent = true;
    for (std::uint64_t i = 0; i < kAfterBaseline; ++i) {
        if (!send_frame(*publisher, make_frame("OVFL", i + 2U, "overflow"), i + 2U)) {
            all_sent = false;
        }
    }
    // @scenario logging/com-logger#Slow subscriber does not fail the publisher
    NX_CHECK(all_sent);

    // The first retained sample reports the evicted prefix as a sequence gap.
    {
        auto got = sub->receive();
        NX_CHECK(got.has_value());
        NX_CHECK(got.has_value() && got->has_value());
        if (got.has_value() && got->has_value()) {
            NX_CHECK((*got)->lost_before() == kAfterBaseline - kDepth);
        }
    }

    // The retained tail is exactly the shared depth.
    std::uint64_t retained = 1U;
    for (;;) {
        auto next = sub->receive();
        if (!next.has_value() || !next->has_value()) {
            break;
        }
        ++retained;
    }
    NX_CHECK(retained == kDepth);
}

// --- Round-trip over iceoryx2 (task 4.1) ---
void test_roundtrip() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/LogRoundTrip");
    NX_CHECK(name.has_value());
    auto subscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(subscriber.has_value());

    logging::ComLogger<> logger;
    logging::ComLogDraft cfg;
    cfg.service_name = "Nexigen/Test/LogRoundTrip";
    cfg.app_id = nexigen::core::AppId::from_literal("TEST");
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());
    NX_CHECK(logger.writer_start_code() == core::ErrorCode::Ok);

    logger.info("roundtrip {}", 42);
    NX_CHECK(logger.flush().has_value());

    std::optional<com::Sample<logging::LogFrame, com::TransportHeader>> got;
    for (int i = 0; i < 1000 && !got.has_value(); ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received->has_value()) {
            got = std::move(*received);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
    NX_CHECK(got.has_value());
    // @scenario logging/com-logger#A frame reaches a subscriber
    NX_CHECK(got->payload().payload_text() == "roundtrip 42");
    NX_CHECK(got->payload().app_id_text() == "TEST");
    NX_CHECK(got->payload().log_level == core::LogLevel::Info);
    // @scenario logging/com-logger#Frame carries the metadata fields
    NX_CHECK(got->payload().timestamp_ns != 0U);
    NX_CHECK(got->payload().thread_id != 0U);
    NX_CHECK(got->payload().pid == static_cast<std::uint32_t>(::getpid()));
    NX_CHECK(got->payload().payload_size == 12U);
    NX_CHECK(got->payload().dropped_counter == 0U);
    NX_CHECK(got->payload().version == logging::LogFrame::format_version);
}

/// @brief Assert the batch boundary notifies once and a clean boundary stays quiet.
///
/// Also proves `on_event()` itself never notifies: the frames were published
/// before this call and the listener must still be quiet at the batch boundary.
///
/// @tparam Sink Sink type exposing `on_batch_end()`.
/// @param listener Event listener bound to the sink's companion event service.
/// @param sink Ice sink whose batch boundary is under test.
template <class Sink> void check_batch_notification(com::EventListener& listener, Sink& sink) {
    // No notification may be pending before the batch boundary: if
    // `on_event()` still notified per frame, these activations would be > 0.
    std::uint64_t pre_activations = 0;
    const auto pre = listener.try_wait([&pre_activations](com::EventId) { ++pre_activations; });
    NX_CHECK(pre.has_value());
    NX_CHECK(pre_activations == 0U); // on_event() does not notify per frame

    sink.on_batch_end();
    std::uint64_t activations = 0;
    for (int attempt = 0; attempt < 100 && activations == 0; ++attempt) {
        const auto drained = listener.try_wait([&activations](com::EventId) { ++activations; });
        NX_CHECK(drained.has_value());
        if (activations == 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    // @scenario logging/com-logger#Notifications coalesce per batch
    NX_CHECK(activations >= 1U);
    std::uint64_t quiet_activations = 0;
    const auto quiet =
        listener.try_wait([&quiet_activations](com::EventId) { ++quiet_activations; });
    NX_CHECK(quiet.has_value());
    NX_CHECK(quiet_activations == 0U); // no publish since the last boundary
    sink.on_batch_end();               // clean boundary: still no notification
    const auto still_quiet =
        listener.try_wait([&quiet_activations](com::EventId) { ++quiet_activations; });
    NX_CHECK(still_quiet.has_value());
    NX_CHECK(quiet_activations == 0U);
}

// --- Drop semantics (task 4.2): ring overflow -> next frame carries the delta
//
// A rejected send_copy() is mapped to SystemError in the sink
// (iceoryx2_sink.hpp:170-175) and surfaces through the worker's event-failure
// latch. The COM transport has no deterministic delivery-failure injection
// point (tests/com/com_test_support.hpp:163-170 pins the error mapping instead), so
// that latch path is covered end-to-end by FailingSink in
// tests/logging/async_worker_test.cpp (event_failure_reporting); this suite
// covers the batch/drop behavior.
void test_drop_semantics() {
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    const auto name = com::ServiceName::create("Nexigen/Test/DropSvc");
    NX_CHECK(name.has_value());
    using Producer = logging::detail::Producer<8, 128, 1>;
    Producer producer;
    NX_CHECK(producer.initialize().has_value());
    producer.set_level(core::LogLevel::Info);

    logging::detail::ComSink<Producer>::Settings settings{};
    fill_service_name(settings.service_name, settings.service_name_len, "Nexigen/Test/DropSvc");
    settings.app_id[0] = 'D';
    settings.app_id[1] = 'R';
    settings.app_id[2] = 'P';
    logging::detail::ComSink<Producer> sink(settings, &producer, &*node);
    NX_CHECK(sink.start().has_value());

    // Subscriber AFTER sink start so the service is already opened by the
    // publisher. Default buffer (~2): a concurrent drain thread reads frames
    // as they arrive, preventing the small buffer from overflowing.
    auto subscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) return;

    // Event service companion opened by sink.start(); the listener proves the
    // batch boundary emits at most one notification for the whole batch.
    const std::string event_service = std::string("Nexigen/Test/DropSvc") + "Event";
    const auto event_name = com::ServiceName::create(event_service.c_str());
    NX_CHECK(event_name.has_value());
    if (!event_name.has_value()) return;
    auto listener = com::EventListener::create(*node, *event_name);
    NX_CHECK(listener.has_value());
    if (!listener.has_value()) return;

    std::vector<logging::LogFrame> frames;
    std::atomic<bool> drain_stop{false};
    std::jthread drain_thread([&] {
        while (!drain_stop.load(std::memory_order_relaxed)) {
            auto received = subscriber->receive();
            if (received && received->has_value()) {
                frames.push_back((*received)->payload());
            } else if (!received) {
                break;
            } else {
                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }
        }
        // final drain
        for (;;) {
            auto received = subscriber->receive();
            if (received && received->has_value()) {
                frames.push_back((*received)->payload());
            } else {
                break;
            }
        }
    });

    // Capacity 8: 8 accepted, 2 overflow -> buffer_full == 2.
    for (int i = 0; i < 10; ++i) {
        producer.emit(core::LogLevel::Info, "drop {}", i);
    }
    NX_CHECK(producer.dropped().buffer_full == 2);

    // Drain the 8 queued records through the sink.
    Producer::record_type rec{};
    int handled = 0;
    while (producer.pop(rec)) {
        sink.on_event(rec);
        ++handled;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    NX_CHECK(handled == 8);

    drain_stop.store(true, std::memory_order_relaxed);
    drain_thread.join();

    NX_CHECK(frames.size() == 8);
    // @scenario logging/com-logger#Overflow is reported in the next frame
    NX_CHECK(frames[0].dropped_counter == 2);
    NX_CHECK(frames[1].dropped_counter == 0);

    check_batch_notification(*listener, sink);
}

// --- Zero-subscriber publication (task 4.3) ---
void test_zero_subscriber() {
    logging::ComLogger<> logger;
    logging::ComLogDraft cfg;
    cfg.service_name = "Nexigen/Test/LogNoSub";
    cfg.app_id = nexigen::core::AppId::from_literal("NONE");
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());

    for (int i = 0; i < 100; ++i) {
        logger.info("no subscriber {}", i);
    }
    // @scenario logging/com-logger#Publication works with zero subscribers
    NX_CHECK(logger.flush().has_value());
    NX_CHECK(logger.quiesce().has_value());
    NX_CHECK(logger.quiesce().has_value()); // idempotent
    NX_CHECK(!logger.flush().has_value());  // barrier gone after quiescence
    const std::string text = logger.to_string();
    NX_CHECK(text.find("ComLogger") != std::string::npos);
    NX_CHECK(std::format("{}", logger) == text);
}

// --- Repeated initialization is rejected without touching the live node/sink ---
void test_repeated_initialize() {
    const std::string service = unique_service("Nexigen/Test/LogRepeat");
    logging::ComLogger<> logger;
    logging::ComLogDraft cfg;
    cfg.service_name = service;
    cfg.app_id = nexigen::core::AppId::from_literal("RPT");
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());

    const core::Status second = logger.initialize(cfg);
    NX_CHECK(!second.has_value());
    if (!second.has_value()) {
        NX_CHECK(second.error() == core::ErrorCode::Conflict);
    }

    // The original worker and transport survive; the logger still flushes.
    NX_CHECK(logger.writer_started());
    logger.info("after repeated init");
    NX_CHECK(logger.flush().has_value());
    NX_CHECK(logger.quiesce().has_value());
}

// --- End-to-end publish throughput (change logging-throughput-followups, D3)
//
// Zero subscribers: the measurement covers producer packing, ring drain, frame
// rendering and send_copy without subscriber backpressure. The number is a
// baseline; the COM suite already owns correctness/overflow coverage, and
// transport timing is environment-heavy, so there is no numeric floor here.
void test_throughput() {
    constexpr std::uint64_t kRecords = 100'000;
    // 131072 records/shard is ~24 MiB of ring storage: keep it off the stack.
    static logging::ComLogger<131072, 128, 1> logger;
    logging::ComLogDraft cfg;
    cfg.service_name = unique_service("Nexigen/Test/LogThroughput");
    cfg.app_id = nexigen::core::AppId::from_literal("TPUT");
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0; // no rate limiting
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());

    // Warm the TLS shard registration and the render/publish path.
    logger.info("ice throughput warmup");
    NX_CHECK(logger.flush().has_value());
    const std::uint64_t drops_before = logger.dropped().buffer_full;

    const auto started = std::chrono::steady_clock::now();
    for (std::uint64_t i = 0; i < kRecords; ++i) {
        logger.info("ice throughput payload {}", i);
    }
    const core::Status flushed = logger.flush();
    const auto finished = std::chrono::steady_clock::now();
    NX_CHECK(flushed.has_value());
    NX_CHECK(logger.dropped().buffer_full == drops_before); // whole burst fit
    NX_CHECK(logger.quiesce().has_value());

    const double seconds = std::chrono::duration<double>(finished - started).count();
    const double records_per_second = seconds > 0.0 ? static_cast<double>(kRecords) / seconds : 0.0;
    std::printf("throughput: ice %.0f records/s (no subscribers)\n", records_per_second);
    NX_CHECK(records_per_second > 0.0); // print-only correctness
}

void test_frame_payload_clipping() {
    const std::string service = unique_service("Nexigen/Test/LogClip");
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());
    auto subscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(subscriber.has_value());
    if (!name.has_value() || !subscriber.has_value()) {
        return;
    }
    logging::ComLogger<128, 512> logger;
    logging::ComLogDraft cfg;
    cfg.service_name = service;
    cfg.app_id = nexigen::core::AppId::from_literal("CLIP");
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());
    const std::string long_message = std::string(250U, 'x') + "TAIL";
    logger.info("{}", std::string_view(long_message));
    NX_CHECK(logger.flush().has_value());
    std::optional<com::Sample<logging::LogFrame, com::TransportHeader>> got;
    for (int i = 0; i < 1000 && !got.has_value(); ++i) {
        auto received = subscriber->receive();
        NX_CHECK(received.has_value());
        if (received.has_value() && received->has_value()) {
            got = std::move(*received);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    NX_CHECK(got.has_value());
    if (got.has_value()) {
        const auto& frame = got->payload();
        // @scenario logging/com-logger#Payload capacity is bounded
        NX_CHECK(frame.payload_size == sizeof(frame.payload));
        NX_CHECK(frame.payload_text().size() == sizeof(frame.payload));
        NX_CHECK(frame.payload_text().find("TAIL") == std::string_view::npos);
    }
    NX_CHECK(logger.quiesce().has_value());
}

struct DropScanProducer {
    mutable std::atomic<int> scans{0};
    logging::DroppedStats dropped() const noexcept {
        scans.fetch_add(1, std::memory_order_relaxed);
        return logging::DroppedStats{.buffer_full = 1U};
    }
};

void test_com_sink_single_drop_scan_per_batch() {
    using Producer = logging::detail::Producer<8, 128, 1>;
    Producer feed;
    NX_CHECK(feed.initialize().has_value());
    feed.set_level(core::LogLevel::Info);
    DropScanProducer scan_producer{};
    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    logging::detail::ComSink<DropScanProducer>::Settings settings{};
    fill_service_name(settings.service_name, settings.service_name_len,
                      unique_service("Nexigen/Test/LogDropScan"));
    settings.app_id[0] = 'S';
    logging::detail::ComSink<DropScanProducer> sink(settings, &scan_producer, &*node);
    NX_CHECK(sink.start().has_value());
    for (int i = 0; i < 3; ++i) {
        feed.emit(core::LogLevel::Info, "scan {}", i);
    }
    Producer::record_type rec{};
    int handled = 0;
    while (feed.pop(rec)) {
        NX_CHECK(sink.on_event(rec).has_value());
        ++handled;
    }
    NX_CHECK(handled == 3);
    // @scenario logging/com-logger#One drop scan per batch
    NX_CHECK(scan_producer.scans.load(std::memory_order_relaxed) == 1);
    sink.on_batch_end();
    feed.emit(core::LogLevel::Info, "next batch");
    NX_CHECK(feed.pop(rec));
    NX_CHECK(sink.on_event(rec).has_value());
    NX_CHECK(scan_producer.scans.load(std::memory_order_relaxed) == 2);
    sink.stop();
}

void test_com_logger_config_closure() {
    NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
    const auto defaults = logging::ValidatedComLoggerConfig::Builder{}.build();
    NX_CHECK(defaults.has_value());
    if (defaults.has_value()) {
        // @scenario logging/com-logger#Default capacity matches the shared shape
        NX_CHECK(defaults->max_subscribers() ==
                 static_cast<std::uint32_t>(logging::kLogServiceMaxSubscribers));
        NX_CHECK(defaults->history_size() ==
                 static_cast<std::uint32_t>(logging::kLogServiceHistoryDepth));
        const logging::SpamProtectionConfig spam_defaults{};
        // @scenario logging/com-logger#Default COM config uses the default anti-spam policy
        NX_CHECK(defaults->policy().spam_protection().enable_repeat_suppression() ==
                 spam_defaults.enable_repeat_suppression());
        NX_CHECK(defaults->policy().spam_protection().repeat_suppression_window_ms() ==
                 spam_defaults.repeat_suppression_window_ms());
        NX_CHECK(defaults->policy().spam_protection().max_messages_per_sec_per_shard() ==
                 spam_defaults.max_messages_per_sec_per_shard());
        NX_CHECK(defaults->policy().spam_protection().bypass_min_level() ==
                 spam_defaults.bypass_min_level());
    }

    logging::ComLogDraft invalid{};
    invalid.service_name.clear();
    std::string_view invalid_field{};
    const auto invalid_result = invalid.build(&invalid_field);
    logging::ComLogger<> never_started;
    // @scenario logging/com-logger#Invalid config is rejected
    NX_CHECK(!invalid_result.has_value());
    if (!invalid_result.has_value()) {
        NX_CHECK(invalid_result.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(!never_started.writer_started());

    logging::ComLogDraft rich{};
    rich.service_name = unique_service("Nexigen/Test/LogConfigSpec");
    rich.app_id = nexigen::core::AppId::from_literal("CNFG");
    rich.policy.initial_level = core::LogLevel::Warning;
    rich.policy.worker_poll_interval_us = 4321U;
    rich.policy.spam_protection.enable_repeat_suppression = true;
    rich.policy.spam_protection.repeat_suppression_window_ms = 77U;
    rich.policy.spam_protection.max_messages_per_sec_per_shard = 13U;
    rich.policy.spam_protection.bypass_min_level = core::LogLevel::Error;
    rich.throttle = nexigen::test_support::throttle_config(true, 5ULL, 1000ULL);
    NX_CHECK(rich.worker_thread.set_name("com-spec").has_value());
    rich.worker_thread.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b101ULL));
    NX_CHECK(
        rich.worker_thread.set_scheduler(nexigen::runtime::SchedulingPolicy::RR, 12).has_value());
    const auto validated = rich.build();
    NX_CHECK(validated.has_value());
    if (!validated.has_value()) {
        return;
    }
    const std::string config_text = validated->to_string();
    // @scenario logging/com-logger#Config round-trips and renders
    NX_CHECK(config_text.find(rich.service_name) != std::string::npos);
    NX_CHECK(config_text.find("worker_thread=ThreadSpec(") != std::string::npos);
    NX_CHECK(config_text.find("worker_poll_interval_us=4321") != std::string::npos);
    NX_CHECK(std::format("{}", *validated) == config_text);
    // @scenario logging/com-logger#COM config diagnostics include anti-spam fields
    NX_CHECK(config_text.find("enable_repeat_suppression=true") != std::string::npos);
    NX_CHECK(config_text.find("repeat_suppression_window_ms=77") != std::string::npos);
    NX_CHECK(config_text.find("max_messages_per_sec_per_shard=13") != std::string::npos);
    NX_CHECK(config_text.find("bypass_min_level=error") != std::string::npos);
    nlohmann::json document;
    to_json(document, *validated);
    const auto parsed = logging::ValidatedComLoggerConfig::from_json(document);
    NX_CHECK(parsed.has_value());
    if (parsed.has_value()) {
        // @scenario logging/com-logger#COM config JSON round-trips the policy
        NX_CHECK(parsed->policy().spam_protection().enable_repeat_suppression());
        NX_CHECK(parsed->policy().spam_protection().repeat_suppression_window_ms() == 77U);
        NX_CHECK(parsed->policy().spam_protection().max_messages_per_sec_per_shard() == 13U);
        NX_CHECK(parsed->policy().spam_protection().bypass_min_level() == core::LogLevel::Error);
        NX_CHECK(parsed->policy().initial_level() == core::LogLevel::Warning);
        NX_CHECK(parsed->policy().worker_poll_interval_us() == 4321U);
        NX_CHECK(parsed->service_name() == rich.service_name);
        NX_CHECK(parsed->worker_thread() == rich.worker_thread);
        NX_CHECK(parsed->max_subscribers() == rich.max_subscribers);
        NX_CHECK(parsed->history_size() == rich.history_size);
    }
}

} // namespace

/// @brief Minimal meter fixture for the per-sink anti-spam test.
struct IceMeter {
    struct Counter {
        std::atomic<std::uint64_t> value{0};
        void add(std::uint64_t delta) noexcept {
            value.fetch_add(delta, std::memory_order_relaxed);
        }
        void inc() noexcept { add(1U); }
    };
    Counter accepted{};
    Counter rate_limited{};
    Counter buffer_full{};
    Counter slot_exhausted{};
    Counter suppressed_repeat{};
    Counter suppressed_rate{};

    template <auto... Policies>
    [[nodiscard]] core::Result<Counter*> create_counter(std::string_view name,
                                                        std::string_view = {}) noexcept {
        if (name == "accepted") return &accepted;
        if (name == "dropped.rate_limited") return &rate_limited;
        if (name == "dropped.buffer_full") return &buffer_full;
        if (name == "dropped.slot_exhausted") return &slot_exhausted;
        if (name == "suppressed_repeat_total") return &suppressed_repeat;
        if (name == "suppressed_rate_total") return &suppressed_rate;
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
};

static_assert(core::concepts::MeterLike<IceMeter>);

void test_anti_spam_policy() {
    using Logger = logging::ComLogger<128, 128, 32, IceMeter>;
    IceMeter meter{};
    Logger logger;
    logging::ComLogDraft cfg;
    cfg.service_name = unique_service("Nexigen/Test/LogSuppress/");
    cfg.policy.initial_level = core::LogLevel::Info;
    cfg.policy.spam_protection.enable_repeat_suppression = true;
    cfg.policy.spam_protection.max_messages_per_sec_per_shard = 0;
    NX_CHECK(logger.initialize(cfg, &meter).has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());
    for (int i = 0; i < 10; ++i) {
        logger.info("suppressed frame");
    }
    logger.info("different frame");
    NX_CHECK(logger.quiesce().has_value());
    // @scenario logging/com-logger#COM logger applies the configured policy
    NX_CHECK(meter.suppressed_repeat.value.load(std::memory_order_relaxed) == 9U);
}

/// Shared LoggerCore parity: the accessors ComLogger used to declare for
/// itself are inherited now, and the diagnostic prefix is unchanged.
void test_core_parity() {
    using Logger = logging::ComLogger<128>;
    Logger logger;
    logging::ComLogDraft cfg;
    cfg.service_name = unique_service("Nexigen/Test/LogCore");
    cfg.policy.initial_level = core::LogLevel::Info;
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_start_code() == core::ErrorCode::Ok);

    NX_CHECK(Logger::capacity() == 128U);
    NX_CHECK(Logger::message_capacity() == 128U);
    NX_CHECK(Logger::max_threads() == 32U);
    const std::uint64_t mask = logger.writer_mask();
    static_cast<void>(mask);

    logger.info("core parity frame");
    NX_CHECK(logger.flush().has_value());
    // The last flush failure diagnostic is part of the shared async surface and
    // stays empty after a clean barrier (spec logging/logger-concept).
    NX_CHECK(logger.flush_diagnostic().empty());
    NX_CHECK(logger.pending() == 0U);
    const std::string dump = logger.to_string();
    // @scenario logging/com-logger#Logger renders its state
    NX_CHECK(dump.find("ComLogger(") == 0U);
    NX_CHECK(dump.find("message_capacity=128") != std::string::npos);
    NX_CHECK(dump.find("writer_started=") != std::string::npos);

    NX_CHECK(logger.quiesce().has_value());
    NX_CHECK(logger.quiesce().has_value());
}

// --- Uniform settings overload and identity-preserving mapping (spec
// logging/logging-settings "Settings initialization is uniform across loggers").
void test_settings_initialize() {
    logging::Settings settings{};
    settings = settings.with_options(
        settings.options()
            .with_initial_log_level(core::LogLevel::Warning)
            .with_worker_poll_interval_us(2000U)
            .with_spam_protection(
                settings.options().spam_protection().with_max_messages_per_sec_per_shard(500U)));

    logging::ComLogger<> logger;
    NX_CHECK(logger.initialize(settings).has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());
    NX_CHECK(logger.level() == core::LogLevel::Warning);
    NX_CHECK(logger.quiesce().has_value());

    // apply_to leaves the transport identity and ice-only limits untouched.
    {
        auto iceoryx2 = settings.sinks().com();
        iceoryx2.throttle = nexigen::test_support::throttle_config(true, 5U, 1'000'000'000ULL);
        settings = settings.with_sinks(settings.sinks().with_com(std::move(iceoryx2)));
    }
    logging::ComLogDraft cfg;
    cfg.service_name = "Nexigen/Test/PreservedIdentity";
    cfg.app_id = nexigen::core::AppId::from_literal("KEEP");
    cfg.max_subscribers = logging::kLogServiceMaxSubscribers;
    cfg.history_size = logging::kLogServiceHistoryDepth;
    NX_CHECK(logging::apply_to(settings, cfg).has_value());
    // @scenario logging/logging-settings#COM transport identity is applied separately
    NX_CHECK(cfg.service_name == "Nexigen/Test/PreservedIdentity");
    NX_CHECK(cfg.app_id.text() == "KEEP");
    NX_CHECK(cfg.max_subscribers == logging::kLogServiceMaxSubscribers);
    NX_CHECK(cfg.history_size == logging::kLogServiceHistoryDepth);
    NX_CHECK(cfg.throttle.enabled);
    // @scenario logging/logging-settings#COM config receives common fields
    NX_CHECK(cfg.policy.initial_level == core::LogLevel::Warning);
    NX_CHECK(cfg.policy.worker_poll_interval_us == 2000U);
    NX_CHECK(cfg.policy.spam_protection.max_messages_per_sec_per_shard == 500U);

    // Capacity overflow is rejected before a node or worker is created.
    logging::Settings too_big = settings;
    too_big = too_big.with_ring_capacity_set(true);
    too_big = too_big.with_options(
        too_big.options().with_spsc_ring_buffer_capacity(128U)); // > this logger's 64
    logging::ComLogger<64, 128> rejected;
    // @scenario logging/logger-options#Explicit capacity above the instantiation is rejected
    const core::Status status = rejected.initialize(too_big);
    NX_CHECK(!status.has_value());
    if (!status.has_value()) {
        NX_CHECK(status.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(!rejected.writer_started());

    // The documented 128/32/128 defaults are explicit requests here and fit a
    // default ComLogger<> (spec logging/logger-options, scenario "Default
    // capacities fit the default logger").
    logging::Settings defaults{};
    defaults = defaults.with_ring_capacity_set(true);
    defaults = defaults.with_options(defaults.options().with_spsc_ring_buffer_capacity(128U));
    defaults = defaults.with_max_threads_set(true);
    defaults = defaults.with_options(defaults.options().with_max_producer_threads(32U));
    defaults = defaults.with_message_capacity_set(true);
    defaults = defaults.with_options(defaults.options().with_message_capacity(128U));
    NX_CHECK((logging::check_capacity<logging::ComLogger<>::capacity(),
                                      logging::ComLogger<>::max_threads(),
                                      logging::ComLogger<>::message_capacity()>(defaults)
                  .has_value()));

    std::printf("ice_settings: uniform settings overload, identity preservation and "
                "capacity rejection verified\n");
}

void test_spool_tap_replay_and_suspend() {
    const std::string service = unique_service("Nexigen/Test/LogSpool");
    const std::string spool_path =
        "/tmp/nexigen-logging-spool-" + std::to_string(static_cast<long long>(::getpid())) + ".db";
    std::remove(spool_path.c_str());
    com::TelemetrySpool spool;
    com::SpoolDraft spool_cfg{};
    spool_cfg.path = spool_path;
    spool_cfg.max_bytes = 64 * 1024;
    const auto spool_validated = com::make_validated_telemetry_spool_config(spool_cfg);
    NX_CHECK(spool_validated.has_value());
    if (spool_validated.has_value()) {
        NX_CHECK(spool.open(*spool_validated).has_value());
    }

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (!node.has_value()) {
        return;
    }
    const auto name = com::ServiceName::create(service.c_str());
    NX_CHECK(name.has_value());
    if (!name.has_value()) {
        return;
    }
    auto subscriber = com::Subscriber<logging::LogFrame, com::TransportHeader>::create(
        *node, *name, logging::log_service_options());
    NX_CHECK(subscriber.has_value());
    if (!subscriber.has_value()) {
        return;
    }

    logging::ComLogger<> logger;
    logging::ComLogDraft cfg;
    cfg.service_name = service;
    cfg.app_id = nexigen::core::AppId::from_literal("LSPL");
    cfg.policy.initial_level = core::LogLevel::Info;
    logger.set_spool(&spool);
    // @scenario logging/com-logger#Frame is offered to the tap
    NX_CHECK(logger.initialize(cfg).has_value());
    wait_writer_started(logger);
    logger.info("spooled log message");
    NX_CHECK(logger.flush().has_value());
    for (int i = 0; i < 2000 && spool.appended() == 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    // @scenario logging/com-logger#Replay republishes the stored frame and header
    NX_CHECK(spool.appended() >= 1);
    NX_CHECK(spool.buffered_records() >= 1);
    spool.set_recorder_ready(true);
    bool received_replay = false;
    for (int i = 0; i < 3000 && !received_replay; ++i) {
        auto got = subscriber->receive();
        if (got.has_value() && got->has_value()) {
            const auto& frame = (*got)->payload();
            if (frame.app_id_text() == "LSPL" &&
                frame.payload_text().find("spooled log message") != std::string_view::npos) {
                const auto& header = (*got)->user_header();
                NX_CHECK(header.publisher_id != 0U);
                NX_CHECK(header.sequence >= 1U);
                received_replay = true;
            }
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    NX_CHECK(received_replay);
    for (int i = 0; i < 2000 && spool.mode() != com::TelemetrySpoolMode::Live; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(spool.mode() == com::TelemetrySpoolMode::Live);

    // Non-terminal suspend/resume releases and recreates the worker/node.
    // @scenario logging/composite-logger#Both mirror members are suspended and resumed
    // @scenario logging/composite-logger#Suspend is not quiescence
    // @scenario logging/composite-logger#Suspended composite renders diagnostics
    NX_CHECK(logger.suspend().has_value());
    NX_CHECK(logger.suspend().has_value());
    NX_CHECK(!logger.writer_started());
    const std::string suspended_diag = logger.to_string();
    NX_CHECK(suspended_diag.find("ComLogger(") == 0U);
    NX_CHECK(logger.resume().has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());
    logger.info("after resume");
    NX_CHECK(logger.flush().has_value());
    NX_CHECK(logger.quiesce().has_value());
    static_cast<void>(std::remove(spool_path.c_str()));
}

void test_lifecycle_and_shape_diagnostics() {
    logging::ComLogger<> fresh;
    NX_CHECK(!fresh.resume().has_value());
    NX_CHECK(fresh.suspend().has_value());
    logging::detail::LogServiceShape shape{};
    char small[4]{};
    NX_CHECK(logging::detail::format_shape_mismatch("svc", shape, nullptr, 0U) == 0U);
    NX_CHECK(logging::detail::format_shape_mismatch("svc", shape, small, sizeof(small)) == 0U);
    char large[512]{};
    NX_CHECK(logging::detail::format_shape_mismatch("svc", shape, large, sizeof(large)) > 0U);

    auto node = com::Node::create();
    NX_CHECK(node.has_value());
    if (node.has_value()) {
        NX_CHECK(!logging::detail::query_log_service_shape(*node, nullptr).has_value());
        const std::string long_name(600U, 'L');
        NX_CHECK(!logging::detail::query_log_service_shape(*node, long_name.c_str()).has_value());
    }

    logging::ComLogDraft invalid_cfg{};
    invalid_cfg.service_name.clear();
    std::string_view field{};
    const auto invalid_config = invalid_cfg.build(&field);
    NX_CHECK(!invalid_config.has_value());
    if (!invalid_config.has_value()) {
        NX_CHECK(invalid_config.error() == nexigen::core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(field.find("service_name") != std::string_view::npos);
    invalid_cfg = logging::ComLogDraft{};
    invalid_cfg.app_id = nexigen::core::AppId{};
    const auto empty_app_config = invalid_cfg.build();
    NX_CHECK(!empty_app_config.has_value());
}

void test_suite_scope_config() {
    NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
    // @scenario logging/com-logger#Standalone explicit logger service name remains allowed
    logging::ComLogDraft standalone{};
    standalone.service_name = unique_service("Nexigen/Test/LogStandaloneExplicit");
    standalone.app_id = core::AppId::from_literal("SLOG");
    NX_CHECK(standalone.validate().has_value());
    {
        logging::ComLogger<> logger;
        NX_CHECK(logger.initialize(standalone).has_value());
        static_cast<void>(logger.quiesce());
    }
    // @scenario com/publish-subscribe#a suite producer without a valid scope fails
    for (const char* invalid_run : {"", "bad/id", "run..42"}) {
        NX_CHECK(::setenv("NEXIGEN_RUN_ID", invalid_run, 1) == 0);
        logging::ComLogDraft invalid_scope{};
        invalid_scope.app_id = core::AppId::from_literal("SLOG");
        const auto valid = invalid_scope.validate();
        NX_CHECK(!valid.has_value() && valid.error() == core::ErrorCode::InvalidArgument);
        logging::ComLogDraft explicit_standalone{};
        explicit_standalone.app_id = core::AppId::from_literal("SLOG");
        explicit_standalone.service_name = "Nexigen/Log/nexigen";
        NX_CHECK(!explicit_standalone.validate().has_value());
    }
    NX_CHECK(::setenv("NEXIGEN_RUN_ID", "run-42", 1) == 0);
    // @scenario logging/com-logger#Suite-mode logger service name is derived
    logging::ComLogDraft scoped{};
    scoped.app_id = core::AppId::from_literal("SLOG");
    NX_CHECK(scoped.service_name == "Nexigen/run-42/Log");
    NX_CHECK(scoped.validate().has_value());
    // @scenario logging/com-logger#Out-of-scope logger service name is rejected
    // @scenario com/publish-subscribe#a suite producer rejects an out-of-scope override
    for (const char* rejected : {"Nexigen/Log/nexigen", "Nexigen/run-7/Log"}) {
        logging::ComLogDraft invalid{};
        invalid.app_id = core::AppId::from_literal("SLOG");
        invalid.service_name = rejected;
        const auto valid = invalid.validate();
        NX_CHECK(!valid.has_value() && valid.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
}

void test_validated_config_initialize() {
    NX_CHECK(::unsetenv("NEXIGEN_RUN_ID") == 0);
    logging::ComLogDraft raw{};
    raw.service_name = unique_service("Nexigen/Test/LogValidated");
    raw.app_id = core::AppId::from_literal("VALD");
    const auto validated = logging::make_validated_com_logger_config(raw);
    NX_CHECK(validated.has_value());
    if (!validated) {
        return;
    }
    logging::ComLogger<> logger;
    NX_CHECK(logger.initialize(*validated).has_value());
    wait_writer_started(logger);
    NX_CHECK(logger.writer_started());
    logger.info("validated iceoryx2 frame");
    NX_CHECK(logger.flush().has_value());
    NX_CHECK(logger.quiesce().has_value());

    logging::ComLogDraft bad = raw;
    bad.service_name.clear();
    std::string_view field{};
    const auto rejected_config = bad.build(&field);
    NX_CHECK(!rejected_config.has_value());
    if (!rejected_config.has_value()) {
        NX_CHECK(rejected_config.error() == core::ErrorCode::InvalidArgument);
    }
    NX_CHECK(field.find("service_name") != std::string_view::npos);
    logging::ComLogger<> rejected;
    NX_CHECK(rejected.initialize(*validated).has_value());
    wait_writer_started(rejected);
    NX_CHECK(rejected.quiesce().has_value());
}

int main() {
    run_suite("log_frame", test_log_frame);
    run_suite("log_service_opts", test_log_service_options);
    run_suite("service_shape", test_service_shape);
    run_suite("config_capacity", test_config_capacity);
    run_suite("incompatible_svc", test_incompatible_service);
    run_suite("three_publishers", test_three_publishers);
    run_suite("burst_no_loss", test_burst_no_loss);
    run_suite("overflow_gap", test_overflow_gap);
    run_suite("roundtrip", test_roundtrip);
    run_suite("drop_semantics", test_drop_semantics);
    run_suite("zero_subscriber", test_zero_subscriber);
    run_suite("repeated_init", test_repeated_initialize);
    run_suite("anti_spam", test_anti_spam_policy);
    run_suite("core_parity", test_core_parity);
    run_suite("throughput", test_throughput);
    run_suite("frame_payload_clip", test_frame_payload_clipping);
    run_suite("drop_scan_per_batch", test_com_sink_single_drop_scan_per_batch);
    run_suite("config_closure", test_com_logger_config_closure);
    run_suite("settings_init", test_settings_initialize);
    run_suite("spool_tap_suspend", test_spool_tap_replay_and_suspend);
    run_suite("lifecycle_diag", test_lifecycle_and_shape_diagnostics);
    run_suite("suite_scope_config", test_suite_scope_config);
    run_suite("validated_config", test_validated_config_initialize);
    std::printf("TOTAL %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

// @scenario logging/com-logger#Logger diagnostics remain unchanged
// @scenario logging/com-logger#Null tap preserves live behavior
// @scenario logging/com-logger#Tap path is allocation-free and non-blocking
