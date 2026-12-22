// EDS parsing, cache, registry, routing and reindex tests.
// Primitive parser/router coverage also lives in nexigen_canopen_tests; the
// duplicated cases here are retained as viewer compatibility coverage.
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>

#include <nexigen/canopen/eds_access.hpp>
#include <nexigen/canopen/eds_data_kind.hpp>
#include <nexigen/canopen/eds_data_type_info.hpp>
#include <nexigen/canopen/eds_limits.hpp>
#include <nexigen/canopen/eds_parse_result.hpp>
#include <nexigen/canopen/eds_parser.hpp>
#include <nexigen/canopen/eds_pdo_mapping.hpp>
#include <nexigen/wire/can/can_message.hpp>

#include "can_record_ring.hpp"
#include "filter_criteria.hpp"
#include <nexigen/canopen/decode/canopen_registry.hpp>
#include "canopen/canopen_reindex.hpp"
#include <nexigen/canopen/decode/eds_library.hpp>
#include <nexigen/canopen/decode/router_bindings.hpp>
#include "suite.hpp"
#include "support/check.hpp"

namespace {

namespace canview = nexigen::canview;
namespace cod = nexigen::canopen::decode;
namespace co = nexigen::canopen;
namespace hwcan = nexigen::wire::can;

constexpr std::string_view kEds = R"([FileInfo]
FileName=test.eds
[DeviceInfo]
VendorName=Test
[1017]
ParameterName=Producer heartbeat time
DataType=0x0006
AccessType=rw
DefaultValue=1000
[1400]
ParameterName=RPDO1 communication
ObjectType=0x9
SubNumber=2
[1400sub0]
ParameterName=Number of entries
DataType=0x0005
DefaultValue=2
[1400sub1]
ParameterName=COB-ID
DataType=0x0007
AccessType=rw
DefaultValue=$NODEID+0x200
[1800]
ParameterName=TPDO1 communication
ObjectType=0x9
SubNumber=2
[1800sub1]
ParameterName=COB-ID
DataType=0x0007
DefaultValue=$NODEID+0x300
[1A00]
ParameterName=TPDO1 mapping
ObjectType=0x9
SubNumber=3
[1A00sub0]
DataType=0x0005
DefaultValue=2
[1A00sub1]
DataType=0x0007
DefaultValue=0x20000020
[1A00sub2]
DataType=0x0007
DefaultValue=0x20010110
[2000]
ParameterName=Compact
ObjectType=0x8
DataType=0x0007
SubNumber=3
CompactSubObj=3
)";

co::EdsParseResult parse_reference() {
    return co::EdsParser::parse(kEds, "test.eds");
}

std::uint64_t push_frame(canview::CanRecordRing& ring, std::uint16_t channel, std::uint32_t can_id,
                         bool extended = false) {
    hwcan::CanMessage message{};
    message.channel_id = channel;
    message.can_id = can_id;
    message.extended = extended;
    message.dlc = 8U;
    message.hardware_timestamp_ns = ring.tail() * 1'000U;
    const std::uint8_t meta = canview::pack_frame_meta(canview::CanRecordKind::Frame);
    return ring.push(message, 0, canview::CanRecordView::no_node, meta, 0U, 0U);
}

void test_eds_parser() {
    const auto parsed = parse_reference();
    NX_CHECK(parsed.ok());
    NX_CHECK(parsed.diagnostics.empty());
    if (!parsed.ok()) {
        return;
    }
    const cod::EdsDictionary& dictionary = *parsed.dictionary;
    NX_CHECK(dictionary.object_count() >= 11U);
    NX_CHECK(dictionary.source_path() == "test.eds");
    NX_CHECK(dictionary.content_hash() != 0U);

    const auto* heartbeat = dictionary.find(0x1017U, 0U);
    NX_CHECK(heartbeat != nullptr);
    if (heartbeat != nullptr) {
        NX_CHECK(heartbeat->name == "Producer heartbeat time");
        NX_CHECK(heartbeat->data_type == 0x0006U);
        NX_CHECK(heartbeat->access == co::EdsAccess::ReadWrite);
        NX_CHECK(heartbeat->has_default);
        NX_CHECK(heartbeat->default_value.value == 1000U);
    }
    const auto* compact = dictionary.find(0x2000U, 2U);
    NX_CHECK(compact != nullptr);
    if (compact != nullptr) {
        NX_CHECK(compact->name == "Compact_2");
    }
    NX_CHECK(dictionary.find(0x2000U, 0U) != nullptr);

    const auto& mappings = dictionary.mappings();
    NX_CHECK(!mappings.empty());
    if (!mappings.empty()) {
        const co::EdsPdoMapping& mapping = mappings.front();
        NX_CHECK(mapping.transmit);
        NX_CHECK(mapping.pdo == 1U);
        NX_CHECK(mapping.count == 2U);
        NX_CHECK(mapping.entries[0].index == 0x2000U);
        NX_CHECK(mapping.entries[0].bits == 32U);
        NX_CHECK(mapping.entries[1].index == 0x2001U);
        NX_CHECK(mapping.entries[1].subindex == 1U);
        NX_CHECK(mapping.entries[1].bits == 16U);
    }

    const auto& cob_ids = dictionary.cob_ids();
    NX_CHECK(cob_ids.size() == 2U);
    for (const auto& entry : cob_ids) {
        if (entry.transmit) {
            NX_CHECK(entry.pdo == 1U);
            NX_CHECK(entry.cob_id.node_relative);
            NX_CHECK(entry.cob_id.resolve(2U) == 0x302U);
        } else {
            NX_CHECK(entry.cob_id.resolve(2U) == 0x202U);
        }
    }

    NX_CHECK(co::eds_data_type(0x0006U).bits == 16U);
    NX_CHECK(co::eds_data_type(0x0004U).signed_value);
    NX_CHECK(co::eds_data_type(0x0008U).kind == co::EdsDataKind::Real);
    NX_CHECK(co::eds_data_type(0x9999U).kind == co::EdsDataKind::Unknown);
    NX_CHECK(co::parse_eds_access("rww") == co::EdsAccess::ReadWriteOutput);

    const auto malformed = co::EdsParser::parse(
        "[2000]\nParameterName=Test\nthis line has no equals\nObjectType=not-a-number\n",
        "bad.eds");
    NX_CHECK(malformed.ok());
    // @scenario hw/can/canopen-viewer#Malformed line
    NX_CHECK(malformed.diagnostics.size() >= 2U);
    NX_CHECK(malformed.diagnostics.front().to_string().find("line") != std::string::npos);

    co::EdsLimits tiny{};
    tiny.max_objects = 2U;
    NX_CHECK(!co::EdsParser::parse(kEds, "tiny.eds", tiny).ok());

    co::EdsLimits name_limit{};
    name_limit.max_name_bytes = 4U;
    const auto truncated =
        co::EdsParser::parse("[2000]\nParameterName=LongName\n", "name.eds", name_limit);
    NX_CHECK(truncated.ok());
    NX_CHECK(!truncated.diagnostics.empty());
    if (truncated.ok()) {
        const auto* object = truncated.dictionary->find(0x2000U, 0U);
        NX_CHECK(object != nullptr && object->name.size() == 4U);
    }

    co::EdsLimits size_limit{};
    size_limit.max_file_bytes = 16U;
    NX_CHECK(!co::EdsParser::parse(kEds, "size.eds", size_limit).ok());
}

std::shared_ptr<const cod::EdsDictionary> make_dictionary(std::string_view content) {
    auto parsed = co::EdsParser::parse(content, "memory.eds");
    if (!parsed.ok()) {
        return nullptr;
    }
    return std::shared_ptr<const cod::EdsDictionary>(std::move(parsed.dictionary));
}

void test_reindex() {
    auto dictionary = make_dictionary(kEds);
    NX_CHECK(dictionary != nullptr);
    auto ring = canview::CanRecordRing::create(1024U);
    NX_CHECK(ring.has_value());
    if (!ring || dictionary == nullptr) {
        return;
    }
    const auto first = push_frame(*ring, 1U, 0x202U);
    const auto second = push_frame(*ring, 1U, 0x302U);
    const auto other = push_frame(*ring, 2U, 0x182U);
    NX_CHECK(ring->find(first)->co_node_index == canview::CanRecordView::no_node);
    NX_CHECK(ring->find(second)->co_node_index == canview::CanRecordView::no_node);

    cod::CanOpenRegistry registry;
    const auto slot = registry.bind(1U, 2U, "Drive", 0U, dictionary, "test.eds");
    NX_CHECK(slot.has_value());
    if (!slot) {
        return;
    }
    cod::CobIdRouter router;
    cod::rebuild_router(router, registry);
    canview::CanOpenReindexer reindexer;
    // @scenario hw/can/canopen-viewer#Binding added after capture
    reindexer.begin(*ring, router);
    NX_CHECK(reindexer.active());
    auto progress = reindexer.step(*ring, 1U);
    NX_CHECK(progress.active);
    while (reindexer.active()) {
        progress = reindexer.step(*ring, 1U);
    }
    NX_CHECK(!progress.active);
    NX_CHECK(reindexer.assigned() >= 2U);
    NX_CHECK(ring->find(first)->co_node_index == *slot);
    NX_CHECK(ring->find(second)->co_node_index == *slot);
    NX_CHECK(ring->find(other)->co_node_index == canview::CanRecordView::no_node);
    NX_CHECK(reindexer.progress().ratio() == 1.0);

    NX_CHECK(registry.unbind(1U, 2U));
    cod::rebuild_router(router, registry);
    // @scenario hw/can/canopen-viewer#Binding removed
    reindexer.begin(*ring, router);
    while (reindexer.active()) {
        static_cast<void>(reindexer.step(*ring, 2U));
    }
    NX_CHECK(ring->find(first)->co_node_index == canview::CanRecordView::no_node);
    NX_CHECK(ring->find(second)->co_node_index == canview::CanRecordView::no_node);
    NX_CHECK(!reindexer.progress().to_string().empty());
}

void test_shared_dictionary_and_routing() {
    const auto dictionary = make_dictionary("[2000]\nParameterName=Plain\nDataType=0x0007\n");
    NX_CHECK(dictionary != nullptr);
    if (!dictionary) {
        return;
    }
    cod::CanOpenRegistry registry;
    const auto two = registry.bind(1U, 2U, "Two", 0U, dictionary, "plain.eds");
    const auto three = registry.bind(1U, 3U, "Three", 0U, dictionary, "plain.eds");
    NX_CHECK(two.has_value() && three.has_value());
    if (!two || !three) {
        return;
    }
    // @scenario hw/can/canopen-viewer#One dictionary, several bindings
    NX_CHECK(registry.find(1U, 2U)->dictionary.get() == dictionary.get());
    NX_CHECK(registry.find(1U, 3U)->dictionary.get() == dictionary.get());
    NX_CHECK(registry.find(1U, 2U)->dictionary->find(0x2000U, 0U)->name == "Plain");
    NX_CHECK(registry.find(1U, 3U)->dictionary->find(0x2000U, 0U)->name == "Plain");

    cod::CobIdRouter router;
    cod::rebuild_router(router, registry);
    const auto default_tpdo = router.lookup(1U, 0x182U, false);
    // @scenario hw/can/canopen-viewer#Default TPDO
    NX_CHECK(default_tpdo.has_value());
    if (default_tpdo) {
        NX_CHECK(default_tpdo->service == co::CoService::Tpdo);
        NX_CHECK(default_tpdo->pdo == 1U);
        NX_CHECK(default_tpdo->node_id == 2U);
        NX_CHECK(!default_tpdo->custom);
    }

    const auto custom_dictionary =
        make_dictionary("[1800]\nObjectType=0x9\nSubNumber=2\n[1800sub1]\nCOB-ID=0x300\n");
    NX_CHECK(custom_dictionary != nullptr);
    if (!custom_dictionary) {
        return;
    }
    cod::CanOpenRegistry custom_registry;
    NX_CHECK(
        custom_registry.bind(1U, 2U, "Drive", 0U, custom_dictionary, "custom.eds").has_value());
    cod::CobIdRouter custom_router;
    cod::rebuild_router(custom_router, custom_registry);
    const auto custom = custom_router.lookup(1U, 0x300U, false);
    // @scenario hw/can/canopen-viewer#Custom COB-ID
    NX_CHECK(custom.has_value());
    if (custom) {
        NX_CHECK(custom->service == co::CoService::Tpdo);
        NX_CHECK(custom->pdo == 1U);
        NX_CHECK(custom->node_id == 2U);
        NX_CHECK(custom->custom);
    }
    NX_CHECK(!custom_router.lookup(1U, 0x182U, false).has_value());
}

void test_same_node_on_two_channels() {
    auto dictionary = make_dictionary(kEds);
    NX_CHECK(dictionary != nullptr);
    auto ring = canview::CanRecordRing::create(64U);
    NX_CHECK(ring.has_value());
    if (!ring || dictionary == nullptr) {
        return;
    }
    const auto first = push_frame(*ring, 1U, 0x202U);
    const auto second = push_frame(*ring, 2U, 0x202U);
    cod::CanOpenRegistry registry;
    const auto slot_one = registry.bind(1U, 2U, "DriveOne", 0U, dictionary, "one.eds");
    const auto slot_two = registry.bind(2U, 2U, "DriveTwo", 0U, dictionary, "two.eds");
    NX_CHECK(slot_one.has_value());
    NX_CHECK(slot_two.has_value());
    if (!slot_one || !slot_two) {
        return;
    }
    NX_CHECK(*slot_one != *slot_two);
    cod::CobIdRouter router;
    cod::rebuild_router(router, registry);
    canview::CanOpenReindexer reindexer;
    reindexer.begin(*ring, router);
    while (reindexer.active()) {
        static_cast<void>(reindexer.step(*ring, 8U));
    }
    const auto first_record = ring->find(first);
    const auto second_record = ring->find(second);
    NX_CHECK(first_record.has_value() && second_record.has_value());
    if (!first_record || !second_record) {
        return;
    }
    NX_CHECK(first_record->co_node_index == *slot_one);
    NX_CHECK(second_record->co_node_index == *slot_two);
    canview::FilterCriteria criteria{};
    criteria.node_filter_active = true;
    criteria.set_node_visible(*slot_one, true);
    criteria.set_node_visible(*slot_two, false);
    // @scenario hw/can/viewer#Same node number on two channels
    NX_CHECK(criteria.matches(*first_record));
    NX_CHECK(!criteria.matches(*second_record));
    criteria.set_node_visible(*slot_one, false);
    criteria.set_node_visible(*slot_two, true);
    NX_CHECK(!criteria.matches(*first_record));
    NX_CHECK(criteria.matches(*second_record));
}

} // namespace

namespace canview_test {

void run_canopen_tests() {
    test_eds_parser();
    test_reindex();
    test_shared_dictionary_and_routing();
    test_same_node_on_two_channels();
}

} // namespace canview_test
