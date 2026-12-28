// Golden layout and wire-identity test for the CAN wire vocabulary.
//
// Written before the `wire` module extraction and kept unchanged (apart from
// the namespace alignment with the move) so a layout or identity regression
// fails the build/test instead of silently breaking `.nxrec` compatibility.
#include <cstddef>
#include <cstdio>
#include <string_view>
#include <type_traits>

#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>

namespace can = nexigen::wire::can;

int run_can_wire_vocabulary_test();
int run_wire_schema_layout_test();

// @scenario wire/can-vocabulary#Golden layout test pins CanMessage
static_assert(sizeof(can::CanMessage) == 112U, "CanMessage size must stay 112 bytes");
static_assert(alignof(can::CanMessage) == 8U, "CanMessage must stay 8-byte aligned");
static_assert(std::is_trivially_copyable_v<can::CanMessage>);

// @scenario wire/can-vocabulary#A layout change fails the golden test
static_assert(offsetof(can::CanMessage, hardware_timestamp_ns) == 0U);
static_assert(offsetof(can::CanMessage, hardware_sequence) == 8U);
static_assert(offsetof(can::CanMessage, idle_duration_ns) == 16U);
static_assert(offsetof(can::CanMessage, can_id) == 24U);
static_assert(offsetof(can::CanMessage, error_flags) == 28U);
static_assert(offsetof(can::CanMessage, frame_flags) == 32U);
static_assert(offsetof(can::CanMessage, channel_id) == 34U);
static_assert(offsetof(can::CanMessage, kind) == 36U);
static_assert(offsetof(can::CanMessage, dlc) == 37U);
static_assert(offsetof(can::CanMessage, extended) == 38U);
static_assert(offsetof(can::CanMessage, timestamp_source) == 39U);
static_assert(offsetof(can::CanMessage, origin) == 40U);
static_assert(offsetof(can::CanMessage, data) == 41U);
static_assert(offsetof(can::CanMessage, reserved) == 105U);

static_assert(sizeof(can::CanMessageBatch) == 11216U, "CanMessageBatch size must stay 11216 bytes");
static_assert(alignof(can::CanMessageBatch) == 8U, "CanMessageBatch must stay 8-byte aligned");
static_assert(std::is_trivially_copyable_v<can::CanMessageBatch>);
static_assert(offsetof(can::CanMessageBatch, first_sequence) == 0U);
static_assert(offsetof(can::CanMessageBatch, channel_id) == 8U);
static_assert(offsetof(can::CanMessageBatch, count) == 10U);
static_assert(offsetof(can::CanMessageBatch, reserved) == 12U);
static_assert(offsetof(can::CanMessageBatch, messages) == 16U);

static_assert(sizeof(can::CanChannelStatus) == 72U, "CanChannelStatus size must stay 72 bytes");
static_assert(alignof(can::CanChannelStatus) == 8U, "CanChannelStatus must stay 8-byte aligned");
static_assert(std::is_trivially_copyable_v<can::CanChannelStatus>);
static_assert(offsetof(can::CanChannelStatus, state) == 0U);
static_assert(offsetof(can::CanChannelStatus, tx_error_counter) == 4U);
static_assert(offsetof(can::CanChannelStatus, rx_error_counter) == 8U);
static_assert(offsetof(can::CanChannelStatus, bus_off_count) == 12U);
static_assert(offsetof(can::CanChannelStatus, error_frame_count) == 16U);
static_assert(offsetof(can::CanChannelStatus, rx_count) == 24U);
static_assert(offsetof(can::CanChannelStatus, tx_count) == 32U);
static_assert(offsetof(can::CanChannelStatus, dropped_count) == 40U);
static_assert(offsetof(can::CanChannelStatus, sequence_gap_count) == 48U);
static_assert(offsetof(can::CanChannelStatus, last_error_flags) == 56U);
static_assert(offsetof(can::CanChannelStatus, timestamp_ns) == 64U);

static_assert(can::CanMessage::max_payload == 64U, "CAN FD payload capacity must stay 64");
// @scenario wire/can-vocabulary#Wire identity names are unchanged
static_assert(std::string_view{can::CanMessageBatch::IOX2_TYPE_NAME} ==
                  "nexigen.hw.can.CanMessageBatch",
              "CanMessageBatch IOX2_TYPE_NAME is a historical wire identity");
static_assert(std::string_view{can::CanChannelStatus::IOX2_TYPE_NAME} ==
                  "nexigen.hw.can.CanChannelStatus",
              "CanChannelStatus IOX2_TYPE_NAME is a historical wire identity");

int main() {
    int failures = run_can_wire_vocabulary_test();
    failures += run_wire_schema_layout_test();
    if (can::CanMessage::max_payload != 64U) {
        ++failures;
    }
    if (std::string_view{can::CanMessageBatch::IOX2_TYPE_NAME} !=
        "nexigen.hw.can.CanMessageBatch") {
        ++failures;
    }
    if (std::string_view{can::CanChannelStatus::IOX2_TYPE_NAME} !=
        "nexigen.hw.can.CanChannelStatus") {
        ++failures;
    }
    std::printf("wire can golden: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
