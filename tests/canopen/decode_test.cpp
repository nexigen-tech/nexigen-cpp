// Headless CANopen decode tests (change canopen-decoders, task 4.1).
//
// The decoders, the node registry, the router rebuild and the EDS cache are
// part of `nexigen::canopen::decode`; these cases build without a viewer.
#include <type_traits>
#include <bit>
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/canopen/eds_pdo_mapping.hpp>
#include <nexigen/canopen/pdo_config_tracker.hpp>
#include <nexigen/wire/can/can_message.hpp>

#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/co_runtime.hpp>
#include <nexigen/canopen/decode/eds_library.hpp>
#include <nexigen/canopen/decode/emcy_decoder.hpp>
#include <nexigen/canopen/decode/pdo_decoder.hpp>
#include <nexigen/canopen/decode/router_bindings.hpp>
#include <nexigen/canopen/decode/sdo_decoder.hpp>

#include "decode_fixtures.hpp"

namespace {

namespace cod = nexigen::canopen::decode;
namespace codt = nexigen::canopen::decode::test;
namespace co = nexigen::canopen;
namespace hwcan = nexigen::wire::can;

int g_checks = 0;
int g_failures = 0;

#define CO_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #__VA_ARGS__);   \
        }                                                                                          \
    } while (false)

void test_nmt_and_heartbeat() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    CO_CHECK(
        fixture.registry.bind(1U, 3U, "Second", 0U, fixture.dictionary, "decode.eds").has_value());
    auto decoder = std::make_unique<cod::CanOpenDecoder>(fixture.registry);
    auto message = codt::make_message(0x000U, {1U, 0U});
    auto decoded = decoder->decode(message, 0U, 1'000U);
    CO_CHECK(decoded.service == cod::CoService::Nmt);
    CO_CHECK(decoded.status == cod::CoDecodeStatus::Ok);
    // @scenario hw/can/canopen-viewer#NMT command
    CO_CHECK(fixture.registry.find(1U, 2U)->nmt_state == cod::NmtState::Operational);
    CO_CHECK(fixture.registry.find(1U, 3U)->nmt_state == cod::NmtState::Operational);

    message = codt::make_message(0x702U, {5U});
    decoded = decoder->decode(message, 0U, 2'000U);
    // @scenario hw/can/canopen-viewer#Heartbeat
    CO_CHECK(decoded.service == cod::CoService::Heartbeat);
    CO_CHECK(decoded.nmt_state == cod::NmtState::Operational);
    CO_CHECK(fixture.registry.find(1U, 2U)->heartbeat_seen);
    CO_CHECK(fixture.registry.find(1U, 2U)->last_heartbeat_ns == 2'000U);

    message = codt::make_message(0x702U, {0U});
    decoded = decoder->decode(message, 0U, 3'000U);
    // @scenario hw/can/canopen-viewer#Boot-up
    CO_CHECK(decoded.nmt_state == cod::NmtState::BootUp);
    CO_CHECK(fixture.registry.find(1U, 2U)->nmt_state == cod::NmtState::BootUp);

    message = codt::make_message(0x000U, {2U, 2U});
    decoded = decoder->decode(message, 0U, 4'000U);
    CO_CHECK(fixture.registry.find(1U, 2U)->nmt_state == cod::NmtState::Stopped);
}

void test_emcy_and_sync() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    auto decoder = std::make_unique<cod::CanOpenDecoder>(fixture.registry);
    auto message = codt::make_message(0x082U, {0x00U, 0x10U, 0x01U, 0U, 0U, 0U, 0U, 0U});
    auto decoded = decoder->decode(message, 0U, 0U);
    // @scenario hw/can/canopen-viewer#EMCY
    CO_CHECK(decoded.service == cod::CoService::Emcy);
    CO_CHECK(decoded.error);
    CO_CHECK(decoded.signal_count == 3U);
    const std::string emcy_text(decoded.text.data());
    CO_CHECK(emcy_text.find("Generic error") != std::string::npos);
    CO_CHECK(emcy_text.find("node 2") != std::string::npos);
    CO_CHECK(emcy_text.find("0x1000") != std::string::npos);
    CO_CHECK(emcy_text.find("register 0x01") != std::string::npos);

    message = codt::make_message(0x080U, {0U});
    decoded = decoder->decode(message, 0U, 0U);
    // @scenario hw/can/canopen-viewer#SYNC is not EMCY
    CO_CHECK(decoded.service == cod::CoService::Sync);
    CO_CHECK(!decoded.error);
}

void test_sdo_upload() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    auto decoder = std::make_unique<cod::CanOpenDecoder>(fixture.registry);
    auto message =
        codt::make_message(0x582U, {0x43U, 0x00U, 0x10U, 0x00U, 0x78U, 0x56U, 0x34U, 0x12U});
    auto decoded = decoder->decode(message, 0U, 0U);
    // @scenario hw/can/canopen-viewer#Expedited read response
    CO_CHECK(decoded.service == cod::CoService::SdoResponse);
    CO_CHECK(decoded.index == 0x1000U);
    CO_CHECK(decoded.signal_count == 1U);
    if (decoded.signal_count == 1U) {
        CO_CHECK(decoded.signals[0].raw == 0x12345678U);
        CO_CHECK(std::string(decoded.signals[0].name) == "DeviceType");
    }
    CO_CHECK(std::string(decoded.text.data()).find("DeviceType") != std::string::npos);

    // Segmented upload: initiate size 10, then two segments.
    message = codt::make_message(0x582U, {0x41U, 0x00U, 0x10U, 0x00U, 0x0AU, 0U, 0U, 0U});
    decoded = decoder->decode(message, 0U, 0U);
    CO_CHECK(decoded.status == cod::CoDecodeStatus::Ok);
    message = codt::make_message(0x582U, {0x02U, 'h', 'e', 'l', 'l', 'o', ' ', 'w'});
    decoded = decoder->decode(message, 0U, 0U);
    CO_CHECK(decoded.status == cod::CoDecodeStatus::Ok);
    message = codt::make_message(0x582U, {0x00U, 'o', 'r', 'l', 'd', 0U, 0U, 0U});
    decoded = decoder->decode(message, 0U, 0U);
    // @scenario hw/can/canopen-viewer#Segmented transfer
    CO_CHECK(std::string(decoded.text.data()).find("complete") != std::string::npos);

    message = codt::make_message(0x582U, {0x41U, 0x00U, 0x10U, 0x00U, 0x88U, 0x13U, 0U, 0U});
    decoded = decoder->decode(message, 0U, 0U);
    // @scenario hw/can/canopen-viewer#Oversized transfer
    CO_CHECK(decoded.status == cod::CoDecodeStatus::TooLarge);
    CO_CHECK(std::string(decoded.text.data()).find("4096") != std::string::npos);
}

void test_sdo_write_and_abort() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    cod::SdoDecoder sdo;
    cod::CoDecoded decoded{};
    auto request = codt::make_message(0x602U, {0x2FU, 0x00U, 0x20U, 0x00U, 0x2AU, 0U, 0U, 0U});
    CO_CHECK(sdo.feed(request, false, decoded, 0U));
    auto response = codt::make_message(0x582U, {0x60U, 0x00U, 0x20U, 0x00U, 0U, 0U, 0U, 0U});
    CO_CHECK(sdo.feed(response, true, decoded, 1U));
    const auto completed = sdo.take_completed();
    CO_CHECK(completed.has_value());
    if (completed.has_value()) {
        CO_CHECK(completed->index == 0x2000U);
        CO_CHECK(completed->subindex == 0U);
        CO_CHECK(completed->size == 1U);
        CO_CHECK(completed->data[0] == 0x2AU);
    }

    auto abort =
        codt::make_message(0x582U, {0x80U, 0x00U, 0x20U, 0x00U, 0x00U, 0x00U, 0x02U, 0x06U});
    CO_CHECK(sdo.feed(abort, true, decoded, 2U));
    // @scenario hw/can/canopen-viewer#Abort
    CO_CHECK(decoded.status == cod::CoDecodeStatus::Aborted);
    CO_CHECK(decoded.abort_code == 0x06020000U);
    CO_CHECK(std::string(decoded.text.data()).find("object does not exist") != std::string::npos);
    CO_CHECK(!sdo.take_completed().has_value());

    // Two node transfers interleave without mixing.
    cod::SdoDecoder isolated;
    cod::CoDecoded node2{};
    cod::CoDecoded node3{};
    CO_CHECK(
        isolated.feed(codt::make_message(0x582U, {0x41U, 0x00U, 0x10U, 0x00U, 0x07U, 0U, 0U, 0U}),
                      true, node2, 0U));
    CO_CHECK(
        isolated.feed(codt::make_message(0x583U, {0x41U, 0x00U, 0x20U, 0x00U, 0x05U, 0U, 0U, 0U}),
                      true, node3, 0U));
    CO_CHECK(isolated.active_assemblies() == 2U);
    CO_CHECK(isolated.feed(codt::make_message(0x582U, {0x02U, 'a', 'b', 'c', 'd', 'e', 'f', 'g'}),
                           true, node2, 1U));
    CO_CHECK(isolated.feed(codt::make_message(0x583U, {0x02U, 'x', 'y', 'z', 'w', 'v', 0U, 0U}),
                           true, node3, 1U));
    CO_CHECK(isolated.feed(codt::make_message(0x582U, {0x00U, 0U, 0U, 0U, 0U, 0U, 0U, 0U}), true,
                           node2, 2U));
    CO_CHECK(isolated.feed(codt::make_message(0x583U, {0x00U, 0U, 0U, 0U, 0U, 0U, 0U, 0U}), true,
                           node3, 3U));
    CO_CHECK(isolated.active_assemblies() == 0U);

    cod::SdoDecoder timing_out;
    CO_CHECK(
        timing_out.feed(codt::make_message(0x582U, {0x41U, 0x00U, 0x10U, 0x00U, 0x0AU, 0U, 0U, 0U}),
                        true, node2, 0U));
    CO_CHECK(timing_out.active_assemblies() == 1U);
    timing_out.expire(cod::SdoDecoder::timeout_ns + 1U);
    CO_CHECK(timing_out.active_assemblies() == 0U);

    // A successful mapping write changes the runtime epoch.
    auto decoder = std::make_unique<cod::CanOpenDecoder>(fixture.registry);
    auto write_request =
        codt::make_message(0x602U, {0x23U, 0x00U, 0x1AU, 0x01U, 0x20U, 0x00U, 0x00U, 0x20U});
    static_cast<void>(decoder->decode(write_request, 0U, 0U));
    auto write_response = codt::make_message(0x582U, {0x60U, 0x00U, 0x1AU, 0x01U, 0U, 0U, 0U, 0U});
    static_cast<void>(decoder->decode(write_response, 0U, 1U));
    const cod::CoNodeRuntime* runtime = decoder->runtime(0U);
    CO_CHECK(runtime != nullptr);
    if (runtime != nullptr) {
        CO_CHECK(runtime->current_epoch() == 1U);
    }
    auto aborted =
        codt::make_message(0x582U, {0x80U, 0x00U, 0x1AU, 0x01U, 0x00U, 0x00U, 0x02U, 0x06U});
    const auto abort_decoded = decoder->decode(aborted, 1U, 2U);
    // @scenario hw/can/canopen-viewer#Failed write
    CO_CHECK(abort_decoded.status == cod::CoDecodeStatus::Aborted);
    if (runtime != nullptr) {
        CO_CHECK(runtime->current_epoch() == 1U);
        CO_CHECK(runtime->current().tpdo[0].entries[0].index == 0x2000U);
    }
}

void test_pdo_decode() {
    const auto dictionary = codt::make_dictionary();
    CO_CHECK(dictionary != nullptr);
    if (dictionary == nullptr) {
        return;
    }
    cod::EdsPdoMapping mapping{};
    mapping.count = 3U;
    mapping.entries[0] = {0x2000U, 0U, 32U};
    mapping.entries[1] = {0x2001U, 0U, 16U};
    mapping.entries[2] = {0x2002U, 0U, 32U};
    auto message =
        codt::make_message(0x182U, {0x78U, 0x56U, 0x34U, 0x12U, 0xFEU, 0xFFU, 0x00U, 0x00U});
    cod::CoDecoded decoded{};
    CO_CHECK(cod::decode_pdo(message, mapping, dictionary.get(), decoded));
    CO_CHECK(decoded.status == cod::CoDecodeStatus::Partial);
    CO_CHECK(decoded.signal_count == 2U);

    cod::EdsPdoMapping unsigned_mapping{};
    unsigned_mapping.count = 1U;
    unsigned_mapping.entries[0] = {0x2000U, 0U, 32U};
    decoded.reset();
    CO_CHECK(cod::decode_pdo(message, unsigned_mapping, dictionary.get(), decoded));
    CO_CHECK(decoded.signal_count == 1U);
    if (decoded.signal_count == 1U) {
        CO_CHECK(decoded.signals[0].raw == 0x12345678U);
        CO_CHECK(std::string(decoded.signals[0].name) == "DrivePosition");
    }

    cod::EdsPdoMapping signed_mapping{};
    signed_mapping.count = 1U;
    signed_mapping.entries[0] = {0x2001U, 0U, 16U};
    decoded.reset();
    CO_CHECK(cod::decode_pdo(message, signed_mapping, dictionary.get(), decoded));
    if (decoded.signal_count == 1U) {
        CO_CHECK(decoded.signals[0].signed_value == 0x5678);
    }

    cod::EdsPdoMapping unknown{};
    unknown.count = 1U;
    unknown.entries[0] = {0x9999U, 0U, 8U};
    decoded.reset();
    CO_CHECK(cod::decode_pdo(message, unknown, dictionary.get(), decoded));
    CO_CHECK(decoded.status == cod::CoDecodeStatus::UnknownObject);
    CO_CHECK(decoded.signal_count == 1U);

    cod::EdsPdoMapping short_mapping{};
    short_mapping.count = 1U;
    short_mapping.entries[0] = {0x2000U, 0U, 32U};
    cod::EdsPdoMapping bit_mapping{};
    bit_mapping.count = 1U;
    bit_mapping.entries[0] = {0x2000U, 0U, 4U};
    auto bit_message = codt::make_message(0x182U, {0x0AU});
    decoded.reset();
    CO_CHECK(cod::decode_pdo(bit_message, bit_mapping, dictionary.get(), decoded));
    if (decoded.signal_count == 1U) {
        CO_CHECK(decoded.signals[0].raw == 10U);
    }

    cod::EdsPdoMapping string_mapping{};
    string_mapping.count = 1U;
    string_mapping.entries[0] = {0x2003U, 0U, 40U};
    auto string_message = codt::make_message(0x182U, {'h', 'e', 'l', 'l', 'o'});
    decoded.reset();
    CO_CHECK(cod::decode_pdo(string_message, string_mapping, dictionary.get(), decoded));
    if (decoded.signal_count == 1U) {
        CO_CHECK(std::string(decoded.signals[0].text.data()) == "hello");
        CO_CHECK(decoded.signals[0].kind == cod::EdsDataKind::String);
    }

    auto short_message = codt::make_message(0x182U, {0x01U});
    decoded.reset();
    CO_CHECK(!cod::decode_pdo(short_message, short_mapping, dictionary.get(), decoded));
    // @scenario hw/can/canopen-viewer#Length mismatch
    CO_CHECK(decoded.status == cod::CoDecodeStatus::Partial);
    CO_CHECK(decoded.signal_count == 0U);

    cod::EdsPdoMapping real_mapping{};
    real_mapping.count = 1U;
    real_mapping.entries[0] = {0x2002U, 0U, 32U};
    auto real_message = codt::make_message(0x182U, {0x00U, 0x00U, 0xC0U, 0x3FU});
    decoded.reset();
    CO_CHECK(cod::decode_pdo(real_message, real_mapping, dictionary.get(), decoded));
    if (decoded.signal_count == 1U) {
        CO_CHECK(decoded.signals[0].real > 1.49 && decoded.signals[0].real < 1.51);
    }

    constexpr std::string_view two16 = R"([2004]
ParameterName=A
DataType=0x0006
[2005]
ParameterName=B
DataType=0x0006
)";
    const auto two_dictionary = co::EdsParser::parse(two16, "two16.eds");
    CO_CHECK(two_dictionary.ok());
    if (two_dictionary.ok()) {
        cod::EdsPdoMapping two_mapping{};
        two_mapping.count = 2U;
        two_mapping.entries[0] = {0x2004U, 0U, 16U};
        two_mapping.entries[1] = {0x2005U, 0U, 16U};
        const auto two_message = codt::make_message(0x182U, {0x34U, 0x12U, 0x78U, 0x56U});
        decoded.reset();
        CO_CHECK(
            cod::decode_pdo(two_message, two_mapping, two_dictionary.dictionary.get(), decoded));
        // @scenario hw/can/canopen-viewer#Byte-aligned PDO
        CO_CHECK(decoded.status == cod::CoDecodeStatus::Ok);
        CO_CHECK(decoded.signal_count == 2U);
        if (decoded.signal_count == 2U) {
            CO_CHECK(std::string(decoded.signals[0].name) == "A");
            CO_CHECK(std::string(decoded.signals[1].name) == "B");
            CO_CHECK(decoded.signals[0].raw == 0x1234U);
            CO_CHECK(decoded.signals[1].raw == 0x5678U);
        }

        cod::EdsPdoMapping packed_mapping{};
        packed_mapping.count = 2U;
        packed_mapping.entries[0] = {0x2004U, 0U, 4U};
        packed_mapping.entries[1] = {0x2005U, 0U, 4U};
        const auto packed_byte = codt::make_message(0x182U, {0xA5U});
        decoded.reset();
        CO_CHECK(
            cod::decode_pdo(packed_byte, packed_mapping, two_dictionary.dictionary.get(), decoded));
        // @scenario hw/can/canopen-viewer#Bit-packed PDO
        CO_CHECK(decoded.status == cod::CoDecodeStatus::Ok);
        CO_CHECK(decoded.signal_count == 2U);
        if (decoded.signal_count == 2U) {
            CO_CHECK(decoded.signals[0].raw == 0x5U);
            CO_CHECK(decoded.signals[1].raw == 0xAU);
        }
    }

    cod::EdsPdoMapping mixed{};
    mixed.count = 2U;
    mixed.entries[0] = {0x9999U, 0U, 8U};
    mixed.entries[1] = {0x2000U, 0U, 32U};
    const auto mixed_message = codt::make_message(0x182U, {0x01U, 0x78U, 0x56U, 0x34U, 0x12U});
    decoded.reset();
    CO_CHECK(cod::decode_pdo(mixed_message, mixed, dictionary.get(), decoded));
    // @scenario hw/can/canopen-viewer#Unknown object
    CO_CHECK(decoded.status == cod::CoDecodeStatus::UnknownObject);
    CO_CHECK(decoded.signal_count == 2U);
    if (decoded.signal_count == 2U) {
        CO_CHECK(decoded.signals[0].kind == co::EdsDataKind::Unknown);
        CO_CHECK(std::string(decoded.signals[0].text.data()).find("0x9999:0") != std::string::npos);
        CO_CHECK(std::string(decoded.signals[1].name) == "DrivePosition");
        CO_CHECK(decoded.signals[1].raw == 0x12345678U);
    }
}

void test_remap_epochs() {
    const auto dictionary = codt::make_dictionary();
    CO_CHECK(dictionary != nullptr);
    if (dictionary == nullptr) {
        return;
    }
    co::PdoConfigTracker tracker;
    tracker.init(*dictionary, 2U);
    CO_CHECK(tracker.current().tpdo_cob[0] == 0x302U);

    cod::CoNodeRuntime runtime;
    runtime.seed(tracker.current());
    CO_CHECK(runtime.current_epoch() == 0U);
    CO_CHECK(runtime.retained_epochs() == 1U);

    const std::array<std::uint8_t, 4> cob_id{0x23U, 0x01U, 0x00U, 0x00U};
    CO_CHECK(tracker.apply_write(0x1800U, 1U, cob_id.data(), cob_id.size()).changed);
    runtime.append(tracker.current());
    CO_CHECK(runtime.current_epoch() == 1U);
    // @scenario hw/can/canopen-viewer#COB-ID change
    CO_CHECK(runtime.current().tpdo_cob[0] == 0x123U);

    const std::array<std::uint8_t, 4> mapping{0x20U, 0x00U, 0x00U, 0x20U};
    CO_CHECK(tracker.apply_write(0x1A00U, 1U, mapping.data(), mapping.size()).changed);
    runtime.append(tracker.current());
    CO_CHECK(runtime.current_epoch() == 2U);
    bool stale = false;
    const co::PdoConfig* old = runtime.snapshot(0U, stale);
    CO_CHECK(old != nullptr && !stale);
    const co::PdoConfig* current = runtime.snapshot(2U, stale);
    CO_CHECK(current != nullptr && !stale);
    if (current != nullptr) {
        CO_CHECK(current->tpdo[0].entries[0].index == 0x2000U);
    }
    CO_CHECK(runtime.snapshot(99U, stale) != nullptr && stale);

    for (std::uint8_t index = 0U; index < 20U; ++index) {
        const std::array<std::uint8_t, 4> value{0x20U, 0x00U, 0x00U, 0x20U};
        CO_CHECK(tracker.apply_write(0x1A00U, 1U, value.data(), value.size()).changed);
        runtime.append(tracker.current());
    }
    CO_CHECK(runtime.retained_epochs() == cod::CoNodeRuntime::snapshot_count);
    CO_CHECK(runtime.snapshot(0U, stale) != nullptr && stale);
}

void test_vocabulary() {
    cod::CoDecoded decoded{};
    decoded.service = cod::CoService::Tpdo;
    decoded.status = cod::CoDecodeStatus::Ok;
    decoded.node_id = 2U;
    decoded.index = 0x2000U;
    cod::CoSignal signal{};
    signal.name = "DrivePosition";
    signal.kind = cod::EdsDataKind::Unsigned;
    signal.bits = 32U;
    signal.raw = 42U;
    std::snprintf(signal.text.data(), signal.text.size(), "42");
    CO_CHECK(decoded.add_signal(signal));
    decoded.set_text("tpdo");
    const nlohmann::json decoded_json = decoded;
    cod::CoDecoded decoded_back{};
    cod::from_json(decoded_json, decoded_back);
    // @scenario hw/can/canopen-viewer#Decoded record
    CO_CHECK(decoded_back.service == cod::CoService::Tpdo);
    CO_CHECK(decoded_back.node_id == 2U);
    CO_CHECK(decoded_back.index == 0x2000U);
    CO_CHECK(decoded_back.signal_count == 1U);
    CO_CHECK(decoded_back.signals[0].raw == 42U);
    CO_CHECK(std::string(decoded_back.signals[0].name) == "DrivePosition");
    CO_CHECK(!decoded_back.to_string().empty());
    CO_CHECK(!decoded_back.signals[0].to_string().empty());

    // @scenario hw/can/canopen-viewer#NMT and service enums
    for (const co::NmtState state : {co::NmtState::BootUp, co::NmtState::Operational}) {
        CO_CHECK(std::format("{}", state) == co::to_string(state));
        const nlohmann::json encoded = state;
        co::NmtState back{};
        co::from_json(encoded, back);
        CO_CHECK(back == state);
    }
    for (const co::CoService service : {co::CoService::Nmt, co::CoService::Tpdo}) {
        CO_CHECK(std::format("{}", service) == co::to_string(service));
        const nlohmann::json encoded = service;
        co::CoService back{};
        co::from_json(encoded, back);
        CO_CHECK(back == service);
    }

    cod::NodeBinding binding{};
    binding.channel_id = 1U;
    binding.node_id = 2U;
    binding.alias = "Drive";
    binding.colour = 0xFF112233U;
    binding.eds_path = "drive.eds";
    binding.eds_hash = 7U;
    const nlohmann::json binding_json = binding;
    cod::NodeBinding binding_back{};
    cod::from_json(binding_json, binding_back);
    // @scenario hw/can/canopen-viewer#Binding struct
    CO_CHECK(binding_back.channel_id == 1U);
    CO_CHECK(binding_back.node_id == 2U);
    CO_CHECK(binding_back.alias == "Drive");
    CO_CHECK(binding_back.eds_path == "drive.eds");
    CO_CHECK(binding_back.eds_hash == 7U);
    CO_CHECK(binding_back.colour == 0xFF112233U);

    cod::CoSignal pdo_signal{};
    pdo_signal.name = "DrivePosition";
    pdo_signal.kind = co::EdsDataKind::Unsigned;
    pdo_signal.valid = true;
    pdo_signal.bits = 32U;
    pdo_signal.raw = 42U;
    pdo_signal.signed_value = 42;
    std::snprintf(pdo_signal.text.data(), pdo_signal.text.size(), "42");
    const nlohmann::json signal_json = pdo_signal;
    cod::CoSignal signal_back{};
    cod::from_json(signal_json, signal_back);
    // @scenario hw/can/canopen-viewer#PDO signal
    CO_CHECK(signal_back.name != nullptr && std::string(signal_back.name) == "DrivePosition");
    CO_CHECK(signal_back.raw == 42U);
    CO_CHECK(signal_back.bits == 32U);
    CO_CHECK(signal_back.kind == co::EdsDataKind::Unsigned);
    CO_CHECK(std::string(signal_back.text.data()) == "42");

    // Converted enum pairs (change json-out-of-line-modules, ADR 0032): the
    // declarations are in the headers and the definitions in the archive.
    for (const cod::CoDecodeStatus status :
         {cod::CoDecodeStatus::Ok, cod::CoDecodeStatus::TooLarge, cod::CoDecodeStatus::Aborted}) {
        nlohmann::json j;
        cod::to_json(j, status);
        cod::CoDecodeStatus back = std::bit_cast<cod::CoDecodeStatus>(
            static_cast<std::underlying_type_t<cod::CoDecodeStatus>>(0xff));
        cod::from_json(j, back);
        CO_CHECK(back == status);
        cod::from_json(nlohmann::json{7}, back);
        CO_CHECK(back == status);
    }
    for (const cod::NodeColourMode mode :
         {cod::NodeColourMode::Node, cod::NodeColourMode::Criticality}) {
        nlohmann::json j;
        cod::to_json(j, mode);
        cod::NodeColourMode back = cod::NodeColourMode::Node;
        cod::from_json(j, back);
        CO_CHECK(back == mode);
    }
}

void test_presentation() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    auto decoder = std::make_unique<cod::CanOpenDecoder>(fixture.registry);
    auto message = codt::make_message(0x082U, {0x00U, 0x10U, 0x01U, 0U, 0U, 0U, 0U, 0U});
    const auto decoded = decoder->decode(message, 0U, 0U);
    // @scenario hw/can/canopen-viewer#Node colour
    CO_CHECK(decoder->colour(decoded) == 0xFF00FF00U);
    decoder->set_colour_mode(cod::NodeColourMode::Criticality);
    // @scenario hw/can/canopen-viewer#Criticality mode
    CO_CHECK(decoder->colour(decoded) == 0xFFE53935U);
    // @scenario hw/can/canopen-viewer#Inspector details
    const std::string inspector = cod::co_inspector_text(decoded);
    CO_CHECK(inspector.find("Emcy") != std::string::npos);
    CO_CHECK(inspector.find("node 2") != std::string::npos);
    CO_CHECK(inspector.find("error_code") != std::string::npos);
    CO_CHECK(inspector.find("error_register") != std::string::npos);
    const auto pdo = decoder->decode(
        codt::make_message(0x302U, {0x78U, 0x56U, 0x34U, 0x12U, 0xFEU, 0xFFU, 0U, 0U}), 0U, 0U);
    const std::string pdo_inspector = cod::co_inspector_text(pdo);
    CO_CHECK(pdo_inspector.find("DrivePosition") != std::string::npos);
    CO_CHECK(pdo_inspector.find("DriveCurrent") != std::string::npos);
    const auto sdo = decoder->decode(
        codt::make_message(0x582U, {0x43U, 0x00U, 0x10U, 0x00U, 0x78U, 0x56U, 0x34U, 0x12U}), 0U,
        0U);
    CO_CHECK(cod::co_inspector_text(sdo).find("0x1000:0") != std::string::npos);
    CO_CHECK(cod::to_string(cod::CoDecodeStatus::Aborted) == "Aborted");
    CO_CHECK(cod::to_string(cod::NodeColourMode::Criticality) == "Criticality");
}

void test_ingest_epochs() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    auto decoder = std::make_unique<cod::CanOpenDecoder>(fixture.registry);
    const auto request =
        codt::make_message(0x602U, {0x23U, 0x00U, 0x1AU, 0x01U, 0x10U, 0x00U, 0x01U, 0x20U});
    CO_CHECK(decoder->feed_frame(request, 0U).routed);
    const auto response = codt::make_message(0x582U, {0x60U, 0x00U, 0x1AU, 0x01U, 0U, 0U, 0U, 0U});
    const auto write = decoder->feed_frame(response, 1U);
    // @scenario hw/can/canopen-viewer#Mapping write
    CO_CHECK(write.config_changed);
    CO_CHECK(write.epoch == 1U);
    CO_CHECK(write.completed_write.has_value());

    static_cast<void>(decoder->feed_frame(codt::make_message(0x702U, {5U}), 2U));
    const cod::NodeBinding* binding = fixture.registry.find(1U, 2U);
    CO_CHECK(binding != nullptr && binding->nmt_state == cod::NmtState::Operational);

    const auto message = codt::make_message(0x302U, {0x78U, 0x56U, 0x34U, 0x12U});
    const auto old = decoder->present(message, 0U, nullptr);
    // @scenario hw/can/canopen-viewer#Dynamic mapping does not reindex
    CO_CHECK(old.map_epoch == 0U);
    CO_CHECK(old.status == cod::CoDecodeStatus::Partial);
    CO_CHECK(old.slot == 0U);
    if (old.signal_count == 1U) {
        CO_CHECK(old.signals[0].bits == 32U);
        CO_CHECK(old.signals[0].raw == 0x12345678U);
    }

    const auto fresh = decoder->present(message, 1U, nullptr);
    CO_CHECK(fresh.map_epoch == 1U);
    CO_CHECK(fresh.status == cod::CoDecodeStatus::Partial);
    if (fresh.signal_count >= 1U) {
        CO_CHECK(fresh.signals[0].bits == 16U);
    }

    // Sequential decode (export/replay path) uses the monitor's current epoch,
    // not the record's capture-time epoch.
    const auto sequential = decoder->decode(message, 0U, 3U);
    CO_CHECK(sequential.status == cod::CoDecodeStatus::Partial);
    if (sequential.signal_count >= 1U) {
        CO_CHECK(sequential.signals[0].bits == 16U);
    }
}

void test_sdo_present() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    auto decoder = std::make_unique<cod::CanOpenDecoder>(fixture.registry);
    static_cast<void>(decoder->feed_frame(
        codt::make_message(0x602U, {0x2FU, 0x00U, 0x20U, 0x00U, 0x2AU, 0U, 0U, 0U}), 0U));
    const auto response = codt::make_message(0x582U, {0x60U, 0x00U, 0x20U, 0x00U, 0U, 0U, 0U, 0U});
    const auto write = decoder->feed_frame(response, 1U);
    CO_CHECK(write.completed_write.has_value());
    if (!write.completed_write.has_value()) {
        return;
    }

    cod::CanOpenDecoder::CompletedWrite completed{};
    completed.index = write.completed_write->index;
    completed.subindex = write.completed_write->subindex;
    completed.size = static_cast<std::uint16_t>(write.completed_write->size);
    const auto decoded = decoder->present(response, 0U, &completed);
    CO_CHECK(decoded.status == cod::CoDecodeStatus::Ok);
    CO_CHECK(std::string(decoded.text.data()).find("SDO write") != std::string::npos);
    CO_CHECK(std::string(decoded.text.data()).find("1 bytes") != std::string::npos);

    auto access =
        codt::make_message(0x582U, {0x43U, 0x00U, 0x10U, 0x00U, 0x78U, 0x56U, 0x34U, 0x12U});
    const auto read = decoder->present(access, 0U, nullptr);
    CO_CHECK(read.status == cod::CoDecodeStatus::Ok);
    CO_CHECK(read.signal_count == 1U);
    if (read.signal_count == 1U) {
        CO_CHECK(read.signals[0].raw == 0x12345678U);
    }
}

std::string read_source(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::string out;
    if (in) {
        in.seekg(0, std::ios::end);
        out.resize(static_cast<std::size_t>(in.tellg()));
        in.seekg(0, std::ios::beg);
        in.read(out.data(), static_cast<std::streamsize>(out.size()));
    }
    return out;
}

std::string ascii_lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return text;
}

void test_decode_layer_surface() {
    const std::filesystem::path root =
        std::filesystem::path{NEXIGEN_DECODE_FIXTURE_DIR}.parent_path().parent_path().parent_path();
    const std::string decode_cmake = read_source(root / "src/canopen/decode/CMakeLists.txt");
    const std::string tests_cmake = read_source(root / "tests/CMakeLists.txt");

    // @scenario canopen/decoders#The decode layer builds without a viewer
    CO_CHECK(decode_cmake.find("add_library(nexigen_canopen_decode") != std::string::npos);
    CO_CHECK(tests_cmake.find("add_executable(nexigen_canopen_decode_tests") != std::string::npos);
    CO_CHECK(tests_cmake.find("target_link_libraries(nexigen_canopen_decode_tests PRIVATE "
                              "nexigen_canopen_decode)") != std::string::npos);
    CO_CHECK(tests_cmake.find("canopen/decode_main.cpp") != std::string::npos);

    // @scenario canopen/decoders#The decode layer has no GUI dependency
    const std::array<std::string_view, 4> forbidden{"imgui", "glfw", "opengl", "tools/"};
    std::vector<std::filesystem::path> decode_files;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(root / "include/nexigen/canopen/decode")) {
        if (entry.is_regular_file()) {
            decode_files.push_back(entry.path());
        }
    }
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(root / "src/canopen/decode")) {
        if (entry.is_regular_file()) {
            decode_files.push_back(entry.path());
        }
    }
    decode_files.push_back(root / "src/canopen/decode/CMakeLists.txt");
    CO_CHECK(!decode_files.empty());
    bool gui_free = true;
    for (const auto& path : decode_files) {
        const std::string text = ascii_lower(read_source(path));
        for (const std::string_view token : forbidden) {
            gui_free = gui_free && text.find(token) == std::string::npos;
        }
    }
    CO_CHECK(gui_free);

    // @scenario canopen/decoders#Decoding is available to a CLI
    const std::string tools_cmake = read_source(root / "tools/CMakeLists.txt");
    const std::size_t canmon = tools_cmake.find("add_executable(nexigen-canmon");
    const std::size_t canmon_end = tools_cmake.find("add_test(NAME nexigen_canmon_help", canmon);
    CO_CHECK(canmon != std::string::npos && canmon_end != std::string::npos);
    if (canmon != std::string::npos && canmon_end != std::string::npos) {
        CO_CHECK(tools_cmake.substr(canmon, canmon_end - canmon).find("nexigen_canopen_decode") !=
                 std::string::npos);
    }
    CO_CHECK(std::filesystem::exists(root / "tools/nexigen-canmon/decode_output.cpp"));

    // @scenario canopen/decoders#The viewer carries no decoder
    const std::filesystem::path viewer_history = root / "tools/nexigen-canview/canopen";
    std::set<std::string> viewer_entries;
    for (const auto& entry : std::filesystem::directory_iterator(viewer_history)) {
        if (entry.is_regular_file()) {
            viewer_entries.insert(entry.path().filename().string());
        }
    }
    const std::set<std::string> expected_viewer{"README.md", "canopen_reindex.cpp",
                                                "canopen_reindex.hpp"};
    CO_CHECK(viewer_entries == expected_viewer);
    for (const char* decoder : {"canopen_decoder.hpp", "pdo_decoder.hpp", "sdo_decoder.hpp",
                                "nmt_decoder.hpp", "emcy_decoder.hpp"}) {
        CO_CHECK(std::filesystem::exists(root / "include/nexigen/canopen/decode" / decoder));
    }
    for (const char* decoder : {"canopen_decoder.cpp", "pdo_decoder.cpp", "sdo_decoder.cpp",
                                "nmt_decoder.cpp", "emcy_decoder.cpp"}) {
        CO_CHECK(std::filesystem::exists(root / "src/canopen/decode" / decoder));
    }

    // @scenario canopen/decoders#The reindex pass stays with its history
    const std::string reindex_hpp =
        read_source(root / "tools/nexigen-canview/canopen/canopen_reindex.hpp");
    const std::string reindex_cpp =
        read_source(root / "tools/nexigen-canview/canopen/canopen_reindex.cpp");
    CO_CHECK(reindex_hpp.find("#include \"can_record_ring.hpp\"") != std::string::npos);
    CO_CHECK(reindex_hpp.find("#include <nexigen/canopen/decode/router_bindings.hpp>") !=
             std::string::npos);
    CO_CHECK(reindex_hpp.find("void begin(const CanRecordRing& ring, const CobIdRouter& router)") !=
             std::string::npos);
    CO_CHECK(reindex_cpp.find("router_->lookup(") != std::string::npos);
    CO_CHECK(reindex_cpp.find("ring.set_co_node_index(seq, slot)") != std::string::npos);

    // @scenario canopen/decoders#Coverage sees the moved lines
    const std::string coverage = read_source(root / "cmake/coverage_report.py");
    CO_CHECK(coverage.find("if len(parts) >= 2 and parts[0] == \"src\":") != std::string::npos);
    CO_CHECK(coverage.find("return parts[1]") != std::string::npos);
    const std::string ratchet = read_source(root / "quality/ratchet.tsv");
    CO_CHECK(ratchet.find("coverage.module\tcanopen\t") != std::string::npos);
    CO_CHECK(std::filesystem::exists(root / "src/canopen/decode/canopen_decoder.cpp"));
}

std::shared_ptr<const cod::EdsDictionary> dictionary_from(std::string_view text) {
    auto parsed = co::EdsParser::parse(text, "memory.eds");
    if (!parsed.ok()) {
        return nullptr;
    }
    return std::shared_ptr<const cod::EdsDictionary>(std::move(parsed.dictionary));
}

void test_registry() {
    const auto dictionary = codt::make_dictionary();
    CO_CHECK(dictionary != nullptr);
    cod::CanOpenRegistry registry;
    const auto slot = registry.bind(1U, 2U, "Drive", 0xFF00FF00U, dictionary, "test.eds");
    CO_CHECK(slot.has_value());
    if (!slot) {
        return;
    }
    CO_CHECK(*slot == 0U);
    const auto* binding = registry.find(1U, 2U);
    CO_CHECK(binding != nullptr);
    if (binding != nullptr) {
        // @scenario hw/can/canopen-viewer#Bind node
        CO_CHECK(binding->alias == "Drive");
        CO_CHECK(binding->colour == 0xFF00FF00U);
        CO_CHECK(binding->eds_hash == dictionary->content_hash());
        CO_CHECK(binding->heartbeat_timeout_ns == 3'000'000'000ULL);
        CO_CHECK(binding->registry_slot == 0U);
    }
    // @scenario hw/can/canopen-viewer#Duplicate pair
    CO_CHECK(!registry.bind(1U, 2U, "Again", 0U, dictionary, "test.eds").has_value());
    const auto replaced =
        registry.bind(1U, 2U, "Replaced", 0xFFFFFFFFU, dictionary, "test.eds", true);
    CO_CHECK(replaced.has_value() && *replaced == *slot);
    CO_CHECK(registry.find(1U, 2U)->alias == "Replaced");
    CO_CHECK(!registry.bind(1U, 0U, "Bad", 0U, nullptr, "").has_value());

    const auto& const_registry = registry;
    CO_CHECK(const_registry.find(7U, 7U) == nullptr);
    CO_CHECK(const_registry.at(cod::CanOpenRegistry::capacity) == nullptr);

    registry.observe_heartbeat(*slot, cod::NmtState::Operational, 1'000'000'000ULL);
    CO_CHECK(registry.find(1U, 2U)->nmt_state == cod::NmtState::Operational);
    // @scenario hw/can/canopen-viewer#Stale heartbeat
    CO_CHECK(!registry.find(1U, 2U)->stale(1'000'000'000ULL + 2'000'000'000ULL));
    CO_CHECK(registry.find(1U, 2U)->stale(1'000'000'000ULL + 4'000'000'000ULL));
    CO_CHECK(registry.find(1U, 2U) != nullptr);

    cod::CanOpenRegistry full;
    std::uint16_t last = 0U;
    for (std::uint8_t node = 1U; node < 128U; ++node) {
        const auto bound = full.bind(1U, node, "", 0U, nullptr, "");
        CO_CHECK(bound.has_value());
        if (bound.has_value()) {
            last = *bound;
        }
    }
    CO_CHECK(full.bind(2U, 1U, "", 0U, nullptr, "").has_value());
    CO_CHECK(full.size() == cod::CanOpenRegistry::capacity);
    const auto overflow = full.bind(2U, 2U, "", 0U, nullptr, "");
    // @scenario hw/can/canopen-viewer#Binding limit
    CO_CHECK(!overflow);
    if (!overflow) {
        CO_CHECK(overflow.error() == nexigen::core::ErrorCode::ResourceExhausted);
    }
    CO_CHECK(full.unbind_slot(last));
    CO_CHECK(full.size() == cod::CanOpenRegistry::capacity - 1U);
}

void test_router() {
    const auto dictionary = codt::make_dictionary();
    CO_CHECK(dictionary != nullptr);
    cod::CanOpenRegistry registry;
    const auto slot = registry.bind(1U, 2U, "Drive", 0U, dictionary, "test.eds");
    CO_CHECK(slot.has_value());
    cod::CobIdRouter router;
    cod::rebuild_router(router, registry);

    const auto tpdo = router.lookup(1U, 0x302U, false);
    CO_CHECK(tpdo.has_value());
    if (tpdo.has_value()) {
        CO_CHECK(tpdo->service == co::CoService::Tpdo);
        CO_CHECK(tpdo->pdo == 1U);
        CO_CHECK(tpdo->custom);
        CO_CHECK(tpdo->slot == *slot);
    }
    CO_CHECK(!router.lookup(1U, 0x182U, false).has_value()); // replaced by custom
    CO_CHECK(router.lookup(1U, 0x202U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x082U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x582U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x602U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x702U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x000U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x080U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x100U, false).has_value());
    // @scenario hw/can/canopen-viewer#Extended frame
    CO_CHECK(!router.lookup(1U, 0x302U, true).has_value());
    CO_CHECK(!router.lookup(2U, 0x302U, false).has_value());

    constexpr std::string_view conflicting = R"([1800]
ObjectType=0x9
SubNumber=2
[1800sub1]
COB-ID=0x302
)";
    const auto conflict_dictionary = dictionary_from(conflicting);
    CO_CHECK(conflict_dictionary != nullptr);
    CO_CHECK(registry.bind(1U, 3U, "Other", 0U, conflict_dictionary, "conflict.eds").has_value());
    cod::rebuild_router(router, registry);
    // @scenario hw/can/canopen-viewer#Conflict
    CO_CHECK(!router.conflicts().empty());
    bool conflict_ok = false;
    for (const auto& conflict : router.conflicts()) {
        if (conflict.can_id == 0x302U) {
            conflict_ok = conflict.kept_slot == *slot && conflict.channel_id == 1U;
        }
    }
    CO_CHECK(conflict_ok);
    const auto kept = router.lookup(1U, 0x302U, false);
    CO_CHECK(kept.has_value());
    if (kept.has_value()) {
        CO_CHECK(kept->slot == *slot);
    }

    constexpr std::string_view disabled = R"([1800]
ObjectType=0x9
SubNumber=2
[1800sub1]
COB-ID=0x80000000
)";
    const auto disabled_dictionary = dictionary_from(disabled);
    CO_CHECK(disabled_dictionary != nullptr);
    cod::CanOpenRegistry disabled_registry;
    CO_CHECK(disabled_registry.bind(1U, 4U, "", 0U, disabled_dictionary, "").has_value());
    cod::CobIdRouter disabled_router;
    cod::rebuild_router(disabled_router, disabled_registry);
    CO_CHECK(!disabled_router.lookup(1U, 0x184U, false).has_value());
}

void write_file(const std::string& path, std::string_view content) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(content.data(), static_cast<std::streamsize>(content.size()));
}

void test_eds_library() {
    const std::string eds = codt::eds_text();
    const std::string path = "/tmp/opencode/canopen-decode-eds-test.eds";
    write_file(path, eds);
    cod::EdsLibrary library;
    auto first = library.load(path);
    CO_CHECK(first.dictionary != nullptr);
    CO_CHECK(!first.from_cache);
    CO_CHECK(library.file_count() == 1U);
    CO_CHECK(library.total_bytes() == eds.size());

    auto second = library.load(path);
    CO_CHECK(second.from_cache);
    // @scenario canopen/core#One dictionary is shared
    CO_CHECK(second.dictionary == first.dictionary);

    write_file(path, eds + "\n; changed\n");
    auto third = library.load(path);
    // @scenario hw/can/canopen-viewer#File changes on disk
    CO_CHECK(third.reloaded);
    CO_CHECK(!third.from_cache);
    CO_CHECK(third.dictionary != nullptr);
    CO_CHECK(third.dictionary != first.dictionary);
    CO_CHECK(third.to_string().find("reloaded=true") != std::string::npos);
    CO_CHECK(library.find(path) != nullptr);

    const std::string budget_path = "/tmp/opencode/canopen-decode-eds-budget.eds";
    const std::string budget_path2 = "/tmp/opencode/canopen-decode-eds-budget2.eds";
    write_file(budget_path, eds);
    write_file(budget_path2, eds);
    cod::EdsLibrary budgeted(eds.size() + 8U);
    CO_CHECK(budgeted.load(budget_path).dictionary != nullptr);
    // @scenario hw/can/canopen-viewer#EDS budget
    const auto over_budget = budgeted.load(budget_path2);
    CO_CHECK(over_budget.failed);
    CO_CHECK(!over_budget.diagnostics.empty());
    CO_CHECK(budgeted.find(budget_path) != nullptr);
    CO_CHECK(budgeted.find(budget_path) != nullptr &&
             budgeted.find(budget_path)->object_count() >= 8U);

    cod::EdsLibrary small_budget(8U);
    CO_CHECK(small_budget.load(path).failed);

    co::EdsLimits tiny{};
    tiny.max_file_bytes = 32U;
    cod::EdsLibrary limited(1024U, tiny);
    CO_CHECK(limited.load(path).failed);

    cod::EdsLibrary keeping_old;
    CO_CHECK(keeping_old.load(path).dictionary != nullptr);
    const std::string bigger = eds + std::string(5000U, ' ');
    write_file("/tmp/opencode/canopen-decode-eds-big.eds", bigger);
    co::EdsLimits small_file{};
    small_file.max_file_bytes = 1024U;
    cod::EdsLibrary old_keep(1024U * 1024U, small_file);
    write_file("/tmp/opencode/canopen-decode-eds-cache.eds", eds);
    CO_CHECK(old_keep.load("/tmp/opencode/canopen-decode-eds-cache.eds").dictionary != nullptr);
    std::ofstream overwrite("/tmp/opencode/canopen-decode-eds-cache.eds",
                            std::ios::binary | std::ios::trunc);
    overwrite << bigger;
    overwrite.close();
    const auto failed_reload = old_keep.load("/tmp/opencode/canopen-decode-eds-cache.eds");
    // @scenario hw/can/canopen-viewer#Oversized file
    CO_CHECK(failed_reload.failed);
    CO_CHECK(!failed_reload.diagnostics.empty());
    CO_CHECK(failed_reload.dictionary != nullptr);
}

} // namespace

namespace nexigen::canopen::decode::test {

int run_decode_tests() {
    test_nmt_and_heartbeat();
    test_emcy_and_sync();
    test_sdo_upload();
    test_sdo_write_and_abort();
    test_pdo_decode();
    test_remap_epochs();
    test_vocabulary();
    test_presentation();
    test_ingest_epochs();
    test_sdo_present();
    test_registry();
    test_router();
    test_eds_library();
    test_decode_layer_surface();
    if (g_failures != 0) {
        std::fprintf(stderr, "canopen decode tests: %d failure(s) in %d check(s)\n", g_failures,
                     g_checks);
        return 1;
    }
    std::printf("canopen decode tests: %d checks passed\n", g_checks);
    return 0;
}

} // namespace nexigen::canopen::decode::test
