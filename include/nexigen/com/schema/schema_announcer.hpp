// nexigen::com — reusable payload-schema announcer (change
// event-schema-announcer).
//
// Owns the run-scoped schema-channel publisher and its periodic re-announcer so
// any event producer can announce its payload type's descriptor without
// re-implementing the transport wiring. Payload-type-agnostic: it knows only a
// `SchemaDescriptor`, never the payload type that produced it.
#pragma once

#include <chrono>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/publish_subscribe_options.hpp>
#include <nexigen/com/pubsub/publisher.hpp>
#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/schema/schema_publisher.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/service_naming.hpp>

namespace nexigen::com {

/// @brief Schema-channel publisher slots reserved by one announcer.
///
/// A run has several producers of distinct payload types — and several producer
/// processes — sharing `Nexigen/<run_id>/Schema`. The first service creation
/// reserves room for all of them so later announcers can connect instead of
/// silently failing against the transport default of one publisher.
inline constexpr std::uint64_t kSchemaMaxPublishers = 16;

/// @brief RAII announcer for one payload type's schema.
///
/// Constructs the run-scoped schema channel, publishes the descriptor
/// immediately, and re-announces it on an interval so a late-starting consumer
/// still learns the schema. The type is payload-type-agnostic: a producer of any
/// event payload passes its own descriptor.
///
/// When `NEXIGEN_RUN_ID` is unset the announcer performs no publication and the
/// producer keeps its unscoped behavior. Construction is cold-path: it opens a
/// transport port and builds no hot-path state.
///
/// @note Construct it once the transport `Node` exists — the same point at
///       which the producer opens its other ports, which may be before the
///       application's run loop. Construction is cold-path and must not be
///       moved into a publication path.
/// @note The announcer owns a worker thread, so it is neither copyable nor
///       movable. Declare it before the producer's worker so it is destroyed
///       after publication stops.
class SchemaAnnouncer {
public:
    /// @brief Open the run's schema channel and start re-announcing.
    /// @param node Transport node the schema channel is opened on; must outlive
    ///        this announcer.
    /// @param descriptor Schema descriptor to announce.
    /// @param interval Re-announce period (default 1 s).
    /// @note A no-op when `NEXIGEN_RUN_ID` is unset; a transport failure (invalid
    ///       name, service creation) is ignored so the producer still publishes
    ///       its payload.
    SchemaAnnouncer(Node& node, SchemaDescriptor descriptor,
                    std::chrono::milliseconds interval = std::chrono::milliseconds(1000))
        : descriptor_(descriptor) {
        if (run_id_from_env().empty()) {
            return;
        }
        const std::string service = run_scoped_service("Schema", "");
        auto name = ServiceName::create(service.c_str());
        if (!name.has_value()) {
            return;
        }
        PublishSubscribeOptions options{};
        options.max_publishers = kSchemaMaxPublishers;
        auto port = Publisher<SchemaDescriptor>::create(node, *name, options);
        if (!port.has_value()) {
            // The service may already exist with the transport default of one
            // publisher slot (e.g. a recorder subscribed first). Fall back to the
            // default so at least one producer still announces its schema.
            port = Publisher<SchemaDescriptor>::create(node, *name);
            if (!port.has_value()) {
                return;
            }
        }
        port_.emplace(std::move(*port));
        announcer_.emplace(&*port_, descriptor, interval);
    }

    /// @brief Stop the re-announcer and release the schema port.
    ~SchemaAnnouncer() = default;

    SchemaAnnouncer(const SchemaAnnouncer&) = delete;
    SchemaAnnouncer& operator=(const SchemaAnnouncer&) = delete;
    SchemaAnnouncer(SchemaAnnouncer&&) = delete;
    SchemaAnnouncer& operator=(SchemaAnnouncer&&) = delete;

    /// @brief Whether the announcer opened the schema channel.
    /// @return `true` when a run id was set and the port opened.
    [[nodiscard]] bool active() const noexcept { return announcer_.has_value(); }

    /// @brief Render the announcer for cold-path diagnostics.
    /// @return `SchemaAnnouncer(name=..., active=...)`.
    [[nodiscard]] std::string to_string() const {
        return std::format("SchemaAnnouncer(name={}, active={})", descriptor_.name_view(),
                           active());
    }

private:
    // The publisher must outlive the re-announcer that borrows it, so `port_` is
    // declared first and destroyed last.
    std::optional<Publisher<SchemaDescriptor>> port_{}; ///< Run-scoped schema port.
    std::optional<SchemaPublisher> announcer_{};        ///< Re-announcer borrowing the port.
    SchemaDescriptor descriptor_{};                     ///< Descriptor owned for diagnostics.
};

/// @brief Free helper mirroring `SchemaAnnouncer::to_string`.
/// @param announcer Announcer to render.
/// @return Human-readable summary.
[[nodiscard]] inline std::string to_string(const SchemaAnnouncer& announcer) {
    return announcer.to_string();
}

} // namespace nexigen::com

/// @brief `std::formatter` for `SchemaAnnouncer`.
template <>
struct std::formatter<nexigen::com::SchemaAnnouncer> : std::formatter<std::string_view> {
    /// @brief Format the announcer through `to_string`.
    /// @tparam Ctx Format context.
    /// @param announcer Announcer to render.
    /// @param ctx Context.
    /// @return Iterator past the text.
    template <class Ctx>
    auto format(const nexigen::com::SchemaAnnouncer& announcer, Ctx& ctx) const {
        const std::string text = announcer.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
