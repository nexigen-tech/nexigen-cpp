// Edge-case coverage for the headless CANopen decode layer (change
// canopen-decoders, task 4.3): the direct NMT/heartbeat helpers, registry
// lifecycle, EDS cache limits, PDO formatting, SDO request/segment rendering
// and the decoder's unavailable/stale paths.
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/pdo_config_tracker.hpp>

#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/canopen_registry.hpp>
#include <nexigen/canopen/decode/co_decoded.hpp>
#include <nexigen/canopen/decode/co_runtime.hpp>
#include <nexigen/canopen/decode/eds_library.hpp>
#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/canopen_decoder.hpp>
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

std::shared_ptr<const cod::EdsDictionary> parse_eds(std::string_view text) {
    auto parsed = co::EdsParser::parse(text, "edge.eds");
    if (!parsed.ok()) {
        return nullptr;
    }
    return std::shared_ptr<const cod::EdsDictionary>(std::move(parsed.dictionary));
}

void test_nmt_helpers() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    cod::CoDecoded decoded{};
    // Broadcast NMT start updates every binding on the channel.
    auto frame = codt::make_message(0x000U, {1U, 0U});
    CO_CHECK(cod::decode_nmt(frame, fixture.registry, decoded));
    CO_CHECK(std::string(decoded.text.data()) == "NMT start -> Operational");
    CO_CHECK(fixture.registry.find(1U, 2U)->nmt_state == cod::NmtState::Operational);

    // Targeted commands exercise each label.
    frame = codt::make_message(0x000U, {2U, 2U});
    CO_CHECK(cod::decode_nmt(frame, fixture.registry, decoded));
    CO_CHECK(std::string(decoded.text.data()).find("stop") != std::string::npos);
    frame = codt::make_message(0x000U, {128U, 2U});
    CO_CHECK(cod::decode_nmt(frame, fixture.registry, decoded));
    CO_CHECK(std::string(decoded.text.data()).find("pre-operational") != std::string::npos);
    frame = codt::make_message(0x000U, {129U, 2U});
    CO_CHECK(cod::decode_nmt(frame, fixture.registry, decoded));
    CO_CHECK(std::string(decoded.text.data()).find("reset node") != std::string::npos);
    frame = codt::make_message(0x000U, {130U, 2U});
    CO_CHECK(cod::decode_nmt(frame, fixture.registry, decoded));
    CO_CHECK(std::string(decoded.text.data()).find("reset communication") != std::string::npos);
    frame = codt::make_message(0x000U, {0x7FU, 2U});
    CO_CHECK(cod::decode_nmt(frame, fixture.registry, decoded));
    CO_CHECK(std::string(decoded.text.data()).find("unknown") != std::string::npos);
    CO_CHECK(decoded.slot == 0U);

    // A non-NMT frame is rejected.
    frame = codt::make_message(0x001U, {1U, 2U});
    CO_CHECK(!cod::decode_nmt(frame, fixture.registry, decoded));

    // Heartbeat updates the bound node and ignores an unbound one.
    auto beat = codt::make_message(0x702U, {5U});
    CO_CHECK(cod::decode_heartbeat(beat, fixture.registry, decoded, 10U));
    CO_CHECK(decoded.slot == 0U);
    CO_CHECK(fixture.registry.find(1U, 2U)->heartbeat_seen);
    beat = codt::make_message(0x703U, {5U});
    CO_CHECK(cod::decode_heartbeat(beat, fixture.registry, decoded, 10U));
    CO_CHECK(
        !cod::decode_heartbeat(codt::make_message(0x001U, {5U}), fixture.registry, decoded, 10U));
}

void test_registry_edges() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    cod::CanOpenRegistry registry;
    const auto slot = registry.bind(1U, 2U, "Drive", 0U, fixture.dictionary, "drive.eds");
    CO_CHECK(slot.has_value());
    if (!slot) {
        return;
    }
    // Same-state and out-of-range state writes are no-ops.
    const std::uint64_t revision = registry.revision();
    registry.set_nmt_state(*slot, cod::NmtState::Unknown);
    CO_CHECK(registry.revision() == revision);
    registry.set_nmt_state(cod::CanOpenRegistry::capacity, cod::NmtState::Operational);
    CO_CHECK(registry.revision() == revision);

    // refresh_dictionary replaces matching paths and refreshes the timeout.
    CO_CHECK(registry.refresh_dictionary("drive.eds", fixture.dictionary, 77U) == 1U);
    CO_CHECK(registry.find(1U, 2U)->eds_hash == 77U);
    CO_CHECK(registry.refresh_dictionary("missing.eds", fixture.dictionary, 1U) == 0U);
    CO_CHECK(registry.refresh_dictionary("drive.eds", nullptr, 0U) == 1U);
    CO_CHECK(registry.find(1U, 2U)->dictionary == nullptr);

    // unbind and clear.
    CO_CHECK(registry.unbind(1U, 2U));
    CO_CHECK(!registry.unbind(1U, 2U));
    CO_CHECK(!registry.unbind_slot(1U));
    static_cast<void>(registry.bind(1U, 3U, "Other", 0U, nullptr, ""));
    registry.clear();
    CO_CHECK(registry.size() == 0U);

    // Non-object JSON leaves the binding untouched.
    cod::NodeBinding binding{};
    binding.alias = "Keep";
    const nlohmann::json not_object = nlohmann::json::array();
    cod::from_json(not_object, binding);
    CO_CHECK(binding.alias == "Keep");
}

void test_eds_library_edges() {
    cod::EdsLibrary missing;
    const auto absent = missing.load("/tmp/opencode/canopen-decode-missing.eds");
    CO_CHECK(absent.failed);
    CO_CHECK(!absent.diagnostics.empty());

    cod::EdsLibrary library;
    for (int index = 0; index < 32; ++index) {
        const std::string path =
            "/tmp/opencode/canopen-decode-limit-" + std::to_string(index) + ".eds";
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file << "[2000]\nParameterName=Value\nDataType=0x0007\n";
        file.close();
        CO_CHECK(library.load(path).dictionary != nullptr);
    }
    CO_CHECK(library.file_count() == 32U);
    const std::string overflow_path = "/tmp/opencode/canopen-decode-limit-overflow.eds";
    std::ofstream overflow(overflow_path, std::ios::binary | std::ios::trunc);
    overflow << "[2000]\nParameterName=Value\n";
    overflow.close();
    const auto limited = library.load(overflow_path);
    CO_CHECK(limited.failed);
    CO_CHECK(!limited.diagnostics.empty());
    library.clear();
    CO_CHECK(library.file_count() == 0U);
}

void test_pdo_edges() {
    const auto dictionary = codt::make_dictionary();
    CO_CHECK(dictionary != nullptr);

    cod::EdsPdoMapping empty{};
    cod::CoDecoded decoded{};
    const auto message = codt::make_message(0x302U, {1U});
    CO_CHECK(!cod::decode_pdo(message, empty, dictionary.get(), decoded));
    CO_CHECK(decoded.status == cod::CoDecodeStatus::Ok);
    CO_CHECK(std::string(decoded.text.data()) == "PDO without mapping");

    // Boolean and unknown-object formatting.
    auto parsed = co::EdsParser::parse("[2004]\nParameterName=Flag\nDataType=0x0001\n", "bool.eds");
    CO_CHECK(parsed.ok());
    if (parsed.ok()) {
        cod::EdsPdoMapping flag{};
        flag.count = 1U;
        flag.entries[0] = {0x2004U, 0U, 1U};
        decoded.reset();
        CO_CHECK(cod::decode_pdo(message, flag, parsed.dictionary.get(), decoded));
        CO_CHECK(std::string(decoded.signals[0].text.data()) == "true");
        const auto zero = codt::make_message(0x302U, {0U});
        decoded.reset();
        CO_CHECK(cod::decode_pdo(zero, flag, parsed.dictionary.get(), decoded));
        CO_CHECK(std::string(decoded.signals[0].text.data()) == "false");
    }

    // A non-printable string byte is skipped.
    cod::EdsPdoMapping string_mapping{};
    string_mapping.count = 1U;
    string_mapping.entries[0] = {0x2003U, 0U, 16U};
    const auto string_message = codt::make_message(0x302U, {'A', 0x01U});
    decoded.reset();
    CO_CHECK(cod::decode_pdo(string_message, string_mapping, dictionary.get(), decoded));
    CO_CHECK(std::string(decoded.signals[0].text.data()) == "A");

    // A null dictionary marks every mapped object unknown.
    cod::EdsPdoMapping one{};
    one.count = 1U;
    one.entries[0] = {0x2000U, 0U, 32U};
    const auto four = codt::make_message(0x302U, {0x01U, 0x00U, 0x00U, 0x00U});
    decoded.reset();
    CO_CHECK(cod::decode_pdo(four, one, nullptr, decoded));
    CO_CHECK(decoded.status == cod::CoDecodeStatus::UnknownObject);
}

void test_sdo_edges() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    cod::SdoDecoder sdo;
    cod::CoDecoded decoded{};

    // Upload request.
    CO_CHECK(sdo.feed(codt::make_message(0x602U, {0x40U, 0x00U, 0x10U, 0x00U, 0, 0, 0, 0}), false,
                      decoded, 0U));
    CO_CHECK(std::string(decoded.text.data()) == "SDO upload request");
    // Segmented download request and segment.
    CO_CHECK(sdo.feed(codt::make_message(0x602U, {0x21U, 0x00U, 0x20U, 0x00U, 0x10U, 0, 0, 0}),
                      false, decoded, 0U));
    CO_CHECK(std::string(decoded.text.data()) == "SDO segmented download request");
    CO_CHECK(sdo.feed(codt::make_message(0x602U, {0x00U, 0, 0, 0, 'a', 'b', 'c', 'd'}), false,
                      decoded, 0U));
    CO_CHECK(std::string(decoded.text.data()) == "SDO segmented download segment");
    // Download acknowledgement renders without a text body.
    CO_CHECK(sdo.feed(codt::make_message(0x582U, {0x60U, 0x00U, 0x20U, 0x00U, 0, 0, 0, 0}), true,
                      decoded, 0U));
    // A frame with an unrecognised SDO command is rejected.
    CO_CHECK(!sdo.feed(codt::make_message(0x602U, {0x10U, 0x00U, 0x20U, 0x00U, 0, 0, 0, 0}), false,
                       decoded, 0U));

    // Named and unnamed upload responses.
    cod::CoDecoded named{};
    CO_CHECK(sdo.feed(
        codt::make_message(0x582U, {0x43U, 0x00U, 0x20U, 0x00U, 0x78U, 0x56U, 0x34U, 0x12U}), true,
        named, 0U, fixture.dictionary.get()));
    CO_CHECK(std::string(named.text.data()).find("DrivePosition") != std::string::npos);
    cod::CoDecoded unnamed{};
    CO_CHECK(sdo.feed(
        codt::make_message(0x582U, {0x43U, 0x99U, 0x99U, 0x00U, 0x01U, 0x00U, 0x00U, 0x00U}), true,
        unnamed, 0U));
    CO_CHECK(std::string(unnamed.text.data()).find("= 0x1") != std::string::npos);

    // A segmented download whose declared size exceeds the buffer.
    sdo.reset();
    cod::CoDecoded other{};
    CO_CHECK(sdo.feed(codt::make_message(0x583U, {0x41U, 0x00U, 0x10U, 0x00U, 0x07U, 0U, 0U, 0U}),
                      true, other, 0U));
    CO_CHECK(sdo.active_assemblies() == 1U);
    cod::CoDecoded too_large{};
    CO_CHECK(sdo.feed(codt::make_message(0x602U, {0x21U, 0x00U, 0x20U, 0x00U, 0x88U, 0x13U, 0, 0}),
                      false, too_large, 0U));
    // @scenario hw/can/canopen-viewer#SDO buffer
    CO_CHECK(std::string(too_large.text.data()).find("4096") != std::string::npos);
    CO_CHECK(sdo.active_assemblies() == 1U);

    sdo.reset();
    CO_CHECK(sdo.active_assemblies() == 0U);
}

void test_decoder_edges() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    cod::CanOpenDecoder decoder{fixture.registry};

    // Completed-write diagnostics.
    cod::CanOpenDecoder::CompletedWrite write{};
    write.index = 0x2000U;
    write.subindex = 1U;
    write.size = 4U;
    CO_CHECK(write.to_string().find("CompletedWrite") != std::string::npos);

    // Unrouted decode and present.
    const auto unrouted = codt::make_message(0x7FFU, {0U});
    CO_CHECK(decoder.decode(unrouted, 0U, 0U).status == cod::CoDecodeStatus::Unavailable);
    CO_CHECK(std::string(decoder.decode(unrouted, 0U, 0U).text.data()).find("no CANopen route") !=
             std::string::npos);
    CO_CHECK(
        std::string(decoder.present(unrouted, 0U, nullptr).text.data()).find("no CANopen route") !=
        std::string::npos);

    // Recorded stateless frames render without advancing the monitor.
    CO_CHECK(decoder.present(codt::make_message(0x000U, {1U, 2U}), 0U, nullptr).service ==
             cod::CoService::Nmt);
    CO_CHECK(decoder.present(codt::make_message(0x702U, {5U}), 0U, nullptr).service ==
             cod::CoService::Heartbeat);
    CO_CHECK(decoder
                 .present(codt::make_message(0x082U, {0x00U, 0x10U, 0x01U, 0U, 0U, 0U, 0U, 0U}), 0U,
                          nullptr)
                 .error);
    CO_CHECK(
        std::string(decoder.present(codt::make_message(0x080U, {0U}), 0U, nullptr).text.data()) ==
        "SYNC");
    CO_CHECK(std::string(
                 decoder.present(codt::make_message(0x100U, {0U, 0U, 0U, 0U, 0U, 0U}), 0U, nullptr)
                     .text.data()) == "TIME");

    decoder.expire(1'000'000'000U);
    CO_CHECK(decoder.runtime(cod::CanOpenRegistry::capacity) == nullptr);

    // A binding without a dictionary leaves a routed PDO without a runtime.
    cod::CanOpenRegistry empty_registry;
    CO_CHECK(empty_registry.bind(1U, 2U, "", 0U, nullptr, "").has_value());
    cod::CanOpenDecoder empty_decoder{empty_registry};
    const auto unbound =
        empty_decoder.decode(codt::make_message(0x302U, {0x78U, 0x56U, 0x34U, 0x12U}), 0U, 0U);
    CO_CHECK(unbound.status == cod::CoDecodeStatus::Unavailable);
    CO_CHECK(std::string(unbound.text.data()).find("PDO without binding") != std::string::npos);

    // Twenty mapping writes evict epoch 0; presenting it reports a stale mapping.
    cod::CanOpenDecoder remapped{fixture.registry};
    for (int index = 0; index < 20; ++index) {
        static_cast<void>(remapped.feed_frame(
            codt::make_message(0x602U, {0x23U, 0x00U, 0x1AU, 0x01U, 0x20U, 0x00U, 0x00U, 0x20U}),
            0U));
        static_cast<void>(remapped.feed_frame(
            codt::make_message(0x582U, {0x60U, 0x00U, 0x1AU, 0x01U, 0U, 0U, 0U, 0U}), 1U));
    }
    const auto stale = remapped.present(
        codt::make_message(0x302U, {0x78U, 0x56U, 0x34U, 0x12U, 0xFEU, 0xFFU, 0U, 0U, 0U, 0U}), 0U,
        nullptr);
    // @scenario hw/can/canopen-viewer#Evicted snapshot
    CO_CHECK(stale.status == cod::CoDecodeStatus::StaleMapping);
    CO_CHECK(stale.mapping_stale);
}

void test_vocabulary_branches() {
    cod::CoDecoded decoded{};
    decoded.set_text(std::string(300U, 'x'));
    CO_CHECK(std::string(decoded.text.data()).size() == decoded.text.size() - 1U);
    decoded.set_text("");
    CO_CHECK(decoded.text[0] == '\0');

    cod::CoSignal unnamed{};
    CO_CHECK(unnamed.to_string().find("name=?") != std::string::npos);
    const nlohmann::json unnamed_json = unnamed;
    CO_CHECK(unnamed_json["name"] == "");

    cod::CoSignal long_name{};
    cod::from_json(nlohmann::json{{"name", std::string(80U, 'n')}}, long_name);
    CO_CHECK(long_name.name != nullptr);
    CO_CHECK(std::string(long_name.name).size() == long_name.name_storage.size() - 1U);

    cod::CoDecoded no_signals{};
    no_signals.set_text("keep");
    cod::from_json(nlohmann::json{{"text", "replaced"}}, no_signals);
    CO_CHECK(std::string(no_signals.text.data()) == "replaced");
    cod::from_json(nlohmann::json{{"signals", 5}}, no_signals);
    CO_CHECK(no_signals.signal_count == 0U);

    cod::CoDecoded zero{};
    CO_CHECK(cod::co_inspector_text(zero).find("0x") == std::string::npos);
    static_cast<void>(zero.add_signal(unnamed));
    CO_CHECK(cod::co_inspector_text(zero).find("? =") != std::string::npos);

    cod::CoDecoded errored{};
    errored.error = true;
    CO_CHECK(cod::co_colour(errored, nullptr, cod::NodeColourMode::Criticality) == 0xFFE53935U);

    cod::CoDecoded out_of_range{};
    out_of_range.slot = cod::CanOpenRegistry::capacity;
    CO_CHECK(cod::co_colour(out_of_range, nullptr, cod::NodeColourMode::Node) == 0xFF9E9E9EU);

    cod::CoNodeRuntime empty_runtime{};
    CO_CHECK(empty_runtime.current_epoch() == 0U);
    CO_CHECK(empty_runtime.current().tpdo_cob[0] == 0U);
    bool stale = false;
    CO_CHECK(empty_runtime.snapshot(0U, stale) == nullptr);
}

void test_registry_branches() {
    cod::NodeBinding binding{};
    CO_CHECK(!binding.stale(100U));

    cod::CanOpenRegistry registry;
    CO_CHECK(!registry.bind(1U, 200U, "", 0U, nullptr, "").has_value());
    CO_CHECK(!registry.unbind_slot(cod::CanOpenRegistry::capacity));
    CO_CHECK(registry.find(9U, 9U) == nullptr);
    CO_CHECK(registry.at(cod::CanOpenRegistry::capacity) == nullptr);
    registry.observe_heartbeat(cod::CanOpenRegistry::capacity, cod::NmtState::Operational, 0U);

    const auto no_producer = parse_eds("[2000]\nParameterName=X\n");
    CO_CHECK(no_producer != nullptr);
    CO_CHECK(registry.bind(1U, 2U, "", 0U, no_producer, "no.eds").has_value());
    CO_CHECK(registry.refresh_dictionary("no.eds", no_producer, 1U) == 1U);

    const auto no_default = parse_eds("[1017]\nDataType=0x0006\n");
    CO_CHECK(no_default != nullptr);
    CO_CHECK(registry.refresh_dictionary("no.eds", no_default, 2U) == 1U);

    const auto zero_default = parse_eds("[1017]\nDataType=0x0006\nDefaultValue=0\n");
    CO_CHECK(zero_default != nullptr);
    CO_CHECK(registry.refresh_dictionary("no.eds", zero_default, 3U) == 1U);

    cod::EdsLibrary library;
    CO_CHECK(library.find("/tmp/opencode/never.eds") == nullptr);
}

void test_decoder_branch_paths() {
    codt::Fixture fixture;
    CO_CHECK(fixture.valid());
    if (!fixture.valid()) {
        return;
    }
    cod::CanOpenDecoder decoder{fixture.registry};

    CO_CHECK(decoder.runtime(5U) == nullptr);
    cod::CoDecoded outside{};
    outside.slot = cod::CanOpenRegistry::capacity;
    CO_CHECK(decoder.colour(outside) == 0xFF9E9E9EU);

    const auto rpdo = decoder.present(
        codt::make_message(0x202U, {0x78U, 0x56U, 0x34U, 0x12U, 0xFEU, 0xFFU, 0x00U, 0x00U}), 0U,
        nullptr);
    CO_CHECK(rpdo.service == cod::CoService::Rpdo);
    CO_CHECK(std::string(rpdo.text.data()).find("RPDO") != std::string::npos);

    CO_CHECK(decoder
                 .present(codt::make_message(0x602U, {0x40U, 0x00U, 0x10U, 0x00U, 0U, 0U, 0U, 0U}),
                          0U, nullptr)
                 .service == cod::CoService::SdoRequest);

    const auto short_sdo = decoder.present(codt::make_message(0x582U, {0x40U, 0x00U}), 0U, nullptr);
    CO_CHECK(short_sdo.signal_count == 0U);

    // The route outlives the binding; the SDO still renders without a name.
    static_cast<void>(fixture.registry.unbind(1U, 2U));
    const auto orphan = decoder.present(
        codt::make_message(0x582U, {0x43U, 0x00U, 0x10U, 0x00U, 0x78U, 0x56U, 0x34U, 0x12U}), 0U,
        nullptr);
    CO_CHECK(orphan.signal_count == 1U);

    static_cast<void>(decoder.decode(codt::make_message(0x703U, {5U}), 0U, 0U));

    cod::CanOpenRegistry two_channels;
    static_cast<void>(two_channels.bind(1U, 2U, "", 0U, fixture.dictionary, "a.eds"));
    static_cast<void>(two_channels.bind(2U, 3U, "", 0U, fixture.dictionary, "b.eds"));
    cod::CanOpenDecoder two_decoder{two_channels};
    static_cast<void>(two_decoder.decode(codt::make_message(0x000U, {1U, 0U}), 0U, 0U));
    CO_CHECK(two_channels.find(1U, 2U)->nmt_state == cod::NmtState::Operational);
    CO_CHECK(two_channels.find(2U, 3U)->nmt_state == cod::NmtState::Unknown);
}

void test_emcy_branches() {
    cod::CoDecoded decoded{};
    CO_CHECK(
        !cod::decode_emcy(codt::make_message(0x001U, {0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U}), decoded));
    cod::CoDecoded short_emcy{};
    CO_CHECK(cod::decode_emcy(codt::make_message(0x082U, {0x00U, 0x10U, 0x01U}), short_emcy));
    CO_CHECK(short_emcy.signal_count == 2U);
}

void test_vocabulary_edges() {
    // Signal capacity and JSON clamps.
    cod::CoDecoded decoded{};
    for (int index = 0; index < 16; ++index) {
        CO_CHECK(decoded.add_signal(cod::CoSignal{}));
    }
    CO_CHECK(!decoded.add_signal(cod::CoSignal{}));

    nlohmann::json many = nlohmann::json::array();
    for (int index = 0; index < 20; ++index) {
        many.push_back(nlohmann::json{{"name", "n"}, {"bits", 8}, {"raw", 1}});
    }
    cod::CoDecoded clamped{};
    const nlohmann::json object = {{"signals", many}};
    cod::from_json(object, clamped);
    CO_CHECK(clamped.signal_count == 16U);

    const nlohmann::json not_object = nlohmann::json::array();
    cod::CoDecoded untouched{};
    untouched.set_text("keep");
    cod::from_json(not_object, untouched);
    CO_CHECK(std::string(untouched.text.data()) == "keep");
    cod::CoSignal signal{};
    cod::from_json(not_object, signal);

    cod::CoDecodeStatus status = cod::CoDecodeStatus::Invalid;
    CO_CHECK(cod::from_string("Aborted", status));
    CO_CHECK(status == cod::CoDecodeStatus::Aborted);
    CO_CHECK(!cod::from_string("nope", status));
    cod::NodeColourMode mode = cod::NodeColourMode::Node;
    CO_CHECK(cod::from_string("Criticality", mode));
    CO_CHECK(!cod::from_string("nope", mode));

    // Colour policy: criticality overrides an abort, and no binding is grey.
    cod::CoDecoded aborted{};
    aborted.status = cod::CoDecodeStatus::Aborted;
    CO_CHECK(cod::co_colour(aborted, nullptr, cod::NodeColourMode::Criticality) == 0xFFE53935U);
    CO_CHECK(cod::co_colour(cod::CoDecoded{}, nullptr, cod::NodeColourMode::Node) == 0xFF9E9E9EU);

    // Runtime ring reset.
    cod::CoNodeRuntime runtime;
    runtime.seed(co::PdoConfig{});
    runtime.reset();
    CO_CHECK(runtime.retained_epochs() == 0U);

    // An empty output span collects nothing.
    codt::Fixture fixture;
    CO_CHECK(cod::collect_bindings(fixture.registry, std::span<co::CobIdBinding>{}) == 0U);
}

} // namespace

namespace nexigen::canopen::decode::test {

int run_decode_edge_tests() {
    test_nmt_helpers();
    test_registry_edges();
    test_eds_library_edges();
    test_pdo_edges();
    test_sdo_edges();
    test_decoder_edges();
    test_vocabulary_edges();
    test_vocabulary_branches();
    test_registry_branches();
    test_decoder_branch_paths();
    test_emcy_branches();
    if (g_failures != 0) {
        std::fprintf(stderr, "canopen decode edge tests: %d failure(s) in %d check(s)\n",
                     g_failures, g_checks);
        return 1;
    }
    std::printf("canopen decode edge tests: %d checks passed\n", g_checks);
    return 0;
}

} // namespace nexigen::canopen::decode::test
