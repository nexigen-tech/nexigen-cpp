file(GLOB_RECURSE NEXIGEN_COM_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

add_library(nexigen_com STATIC ${NEXIGEN_COM_SOURCES})
add_library(nexigen::com ALIAS nexigen_com)

target_include_directories(nexigen_com PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(nexigen_com PUBLIC
    $<$<PLATFORM_ID:Linux>:_GNU_SOURCE>)
target_link_libraries(nexigen_com PUBLIC nexigen_core nexigen_runtime
    iceoryx2-cxx::static-lib-cxx)
# Do not mutate the third-party iceoryx2 target's RTTI options here:
# nexigen_options supplies the COM-wide RTTI mode to every project target
# (ADR 0048).

target_sources(nexigen_com
    PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}/include"
    FILES
        "../../include/nexigen/com/concepts/bounded_payload_concept.hpp"
        "../../include/nexigen/com/concepts/event_payload_concept.hpp"
        "../../include/nexigen/com/concepts/message_concept.hpp"
        "../../include/nexigen/com/e2e/e2e_client.hpp"
        "../../include/nexigen/com/e2e/e2e_codec.hpp"
        "../../include/nexigen/com/e2e/e2e_config.hpp"
        "../../include/nexigen/com/e2e/e2e_message.hpp"
        "../../include/nexigen/com/e2e/e2e_profile.hpp"
        "../../include/nexigen/com/e2e/e2e_publisher.hpp"
        "../../include/nexigen/com/e2e/e2e_receiver.hpp"
        "../../include/nexigen/com/e2e/e2e_server.hpp"
        "../../include/nexigen/com/e2e/e2e_state.hpp"
        "../../include/nexigen/com/e2e/e2e_status.hpp"
        "../../include/nexigen/com/e2e/e2e_subscriber.hpp"
        "../../include/nexigen/com/error_mapping.hpp"
        "../../include/nexigen/com/event/event.hpp"
        "../../include/nexigen/com/event/event_channel.hpp"
        "../../include/nexigen/com/event/event_consumer.hpp"
        "../../include/nexigen/com/event/event_consumer_set.hpp"
        "../../include/nexigen/com/event/event_consumer_stats.hpp"
        "../../include/nexigen/com/event/event_header.hpp"
        "../../include/nexigen/com/event/event_id.hpp"
        "../../include/nexigen/com/event/event_options.hpp"
        "../../include/nexigen/com/event/event_producer.hpp"
        "../../include/nexigen/com/event/event_producer_stats.hpp"
        "../../include/nexigen/com/event/event_time.hpp"
        "../../include/nexigen/com/event/hardware_event.hpp"
        "../../include/nexigen/com/event/i_event_consumer.hpp"
        "../../include/nexigen/com/event_sequence_tracker.hpp"
        "../../include/nexigen/com/event_time_source.hpp"
        "../../include/nexigen/com/field/field.hpp"
        "../../include/nexigen/com/pubsub/callback_progression.hpp"
        "../../include/nexigen/com/pubsub/channel_config.hpp"
        "../../include/nexigen/com/pubsub/client.hpp"
        "../../include/nexigen/com/pubsub/empty_payload.hpp"
        "../../include/nexigen/com/pubsub/error.hpp"
        "../../include/nexigen/com/pubsub/hardware_metadata.hpp"
        "../../include/nexigen/com/pubsub/loss_info.hpp"
        "../../include/nexigen/com/pubsub/loss_reason.hpp"
        "../../include/nexigen/com/pubsub/node.hpp"
        "../../include/nexigen/com/pubsub/pending_response.hpp"
        "../../include/nexigen/com/pubsub/publish_outcome.hpp"
        "../../include/nexigen/com/pubsub/publish_subscribe_options.hpp"
        "../../include/nexigen/com/pubsub/publisher.hpp"
        "../../include/nexigen/com/pubsub/raw_subscriber.hpp"
        "../../include/nexigen/com/pubsub/run_scope.hpp"
        "../../include/nexigen/com/pubsub/safe_id.hpp"
        "../../include/nexigen/com/pubsub/sample.hpp"
        "../../include/nexigen/com/pubsub/sample_mut.hpp"
        "../../include/nexigen/com/pubsub/server.hpp"
        "../../include/nexigen/com/pubsub/service_manifest.hpp"
        "../../include/nexigen/com/pubsub/service_name.hpp"
        "../../include/nexigen/com/pubsub/service_naming.hpp"
        "../../include/nexigen/com/pubsub/subscriber.hpp"
        "../../include/nexigen/com/pubsub/timestamp_domain.hpp"
        "../../include/nexigen/com/pubsub/transport_header.hpp"
        "../../include/nexigen/com/pubsub/variable_payload_options.hpp"
        "../../include/nexigen/com/pubsub/variable_publisher.hpp"
        "../../include/nexigen/com/pubsub/variable_sample.hpp"
        "../../include/nexigen/com/pubsub/variable_sample_mut.hpp"
        "../../include/nexigen/com/pubsub/variable_subscriber.hpp"
        "../../include/nexigen/com/pubsub/wait_outcome.hpp"
        "../../include/nexigen/com/pubsub/wait_set_attachment_id.hpp"
        "../../include/nexigen/com/pubsub/wait_set_guard.hpp"
        "../../include/nexigen/com/pubsub/waitset.hpp"
        "../../include/nexigen/com/schema/schema_announcer.hpp"
        "../../include/nexigen/com/schema/schema_descriptor.hpp"
        "../../include/nexigen/com/schema/schema_publisher.hpp"
        "../../include/nexigen/com/telemetry_spool.hpp"
        "../../include/nexigen/com/telemetry_spool_config.hpp"
        "../../include/nexigen/com/telemetry_stream_kind.hpp"
        "../../include/nexigen/com/variable_payload_type.hpp"
        "../../include/nexigen/com/video/video_frame.hpp"
        "../../include/nexigen/com/video/video_frame_schema.hpp"
        "../../include/nexigen/com/video/video_stream_config.hpp"
)

target_sources(nexigen_com
    PRIVATE
)
nexigen_precompile(nexigen_com)
