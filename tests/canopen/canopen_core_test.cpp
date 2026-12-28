// nexigen::canopen core primitives — transport-independent tests.
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/canopen/cob_id_router.hpp>
#include <nexigen/canopen/cob_id_router.hpp>
#include <nexigen/canopen/cob_id_router.hpp>
#include <nexigen/canopen/cob_id_router.hpp>
#include <nexigen/canopen/co_service.hpp>
#include <nexigen/canopen/eds_access.hpp>
#include <nexigen/canopen/eds_data_kind.hpp>
#include <nexigen/canopen/eds_data_kind.hpp>
#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/eds_parser.hpp>
#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/eds_object.hpp>
#include <nexigen/canopen/eds_parser.hpp>
#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/emcy_event.hpp>
#include <nexigen/canopen/emcy_event.hpp>
#include <nexigen/canopen/heartbeat_event.hpp>
#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/monitor.hpp>
#include <nexigen/canopen/monitor_frame_result.hpp>
#include <nexigen/canopen/nmt_command.hpp>
#include <nexigen/canopen/nmt_command_event.hpp>
#include <nexigen/canopen/nmt_state.hpp>
#include <nexigen/canopen/pdo_config.hpp>
#include <nexigen/canopen/pdo_config_tracker.hpp>
#include <nexigen/canopen/pdo_decode_result.hpp>
#include <nexigen/canopen/pdo_decode_result.hpp>
#include <nexigen/canopen/sdo_event.hpp>
#include <nexigen/canopen/sdo_assembler.hpp>
#include <nexigen/canopen/sdo_assembler.hpp>
#include <nexigen/canopen/sdo_event_kind.hpp>
#include <nexigen/wire/can/can_message.hpp>

namespace {

std::atomic<bool> g_allocation_armed{false};
std::atomic<std::uint64_t> g_allocation_count{0};

} // namespace

void* operator new(std::size_t size) {
    if (g_allocation_armed.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1U, std::memory_order_relaxed);
    }
    void* memory = std::malloc(size == 0U ? 1U : size);
    if (memory == nullptr) {
        std::abort();
    }
    return memory;
}

void* operator new[](std::size_t size) {
    if (g_allocation_armed.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1U, std::memory_order_relaxed);
    }
    void* memory = std::malloc(size == 0U ? 1U : size);
    if (memory == nullptr) {
        std::abort();
    }
    return memory;
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    if (g_allocation_armed.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1U, std::memory_order_relaxed);
    }
    return std::malloc(size == 0U ? 1U : size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    if (g_allocation_armed.load(std::memory_order_relaxed)) {
        g_allocation_count.fetch_add(1U, std::memory_order_relaxed);
    }
    return std::malloc(size == 0U ? 1U : size);
}

void operator delete(void* memory) noexcept {
    std::free(memory);
}
void operator delete[](void* memory) noexcept {
    std::free(memory);
}
void operator delete(void* memory, std::size_t) noexcept {
    std::free(memory);
}
void operator delete[](void* memory, std::size_t) noexcept {
    std::free(memory);
}

namespace {

void allocation_counter_arm() noexcept {
    g_allocation_count.store(0U, std::memory_order_relaxed);
    g_allocation_armed.store(true, std::memory_order_release);
}

std::uint64_t allocation_counter_disarm() noexcept {
    g_allocation_armed.store(false, std::memory_order_release);
    return g_allocation_count.load(std::memory_order_relaxed);
}

} // namespace

namespace {

namespace co = nexigen::canopen;
namespace hwcan = nexigen::wire::can;

int failures = 0;

void check(bool condition, const char* text, int line) {
    if (!condition) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, text);
        ++failures;
    }
}

#define CO_CHECK(condition) check((condition), #condition, __LINE__)

constexpr std::string_view kEds = R"([1000]
ParameterName=DeviceType
DataType=0x0007
[1017]
DataType=0x0006
DefaultValue=1000
[1400]
ObjectType=0x9
SubNumber=2
[1400sub1]
COB-ID=$NODEID+0x200
[1800]
ObjectType=0x9
SubNumber=2
[1800sub1]
COB-ID=$NODEID+0x300
[1A00]
ObjectType=0x9
SubNumber=4
[1A00sub1]
DefaultValue=0x20000020
[1A00sub2]
DefaultValue=0x20010010
[1A00sub3]
DefaultValue=0x20020020
[2000]
ParameterName=DrivePosition
DataType=0x0007
DefaultValue=0x12345678
[2001]
ParameterName=DriveCurrent
DataType=0x0003
[2002]
ParameterName=DriveTemperature
DataType=0x0008
[2003]
ParameterName=DriveName
DataType=0x0009
)";

std::unique_ptr<co::EdsDictionary> make_dictionary() {
    auto parsed = co::EdsParser::parse(kEds, "core.eds");
    if (!parsed.ok()) {
        return nullptr;
    }
    return std::move(parsed.dictionary);
}

hwcan::CanMessage make_message(std::uint32_t can_id, std::initializer_list<std::uint8_t> data) {
    hwcan::CanMessage message{};
    message.channel_id = 1U;
    message.can_id = can_id;
    message.dlc = static_cast<std::uint8_t>(data.size());
    std::size_t index = 0U;
    for (const std::uint8_t value : data) {
        if (index < message.data.size()) {
            message.data[index++] = value;
        }
    }
    return message;
}

[[nodiscard]] std::string read_repo_file(const char* relative_path) {
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    std::ifstream input(root / relative_path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

template <class Enum> void check_enum(Enum first, std::string_view first_name) {
    // @scenario canopen/core#Enum round-trip
    CO_CHECK(co::to_string(first) == first_name);
    CO_CHECK(std::format("{}", first) == first_name);
    Enum parsed{};
    CO_CHECK(co::from_string(first_name, parsed));
    CO_CHECK(parsed == first);
    const nlohmann::json encoded = first;
    CO_CHECK(encoded.is_string());
    Enum decoded{};
    co::from_json(encoded, decoded);
    CO_CHECK(decoded == first);
    Enum untouched = first;
    // @scenario canopen/core#Hostile JSON
    co::from_json(nlohmann::json{123}, untouched);
    CO_CHECK(untouched == first);
    co::from_json(nlohmann::json{"no-such-value"}, untouched);
    CO_CHECK(untouched == first);
}

void test_vocabulary() {
    check_enum(co::NmtState::Operational, "Operational");
    check_enum(co::CoService::Tpdo, "Tpdo");
    check_enum(co::EdsAccess::ReadWrite, "ReadWrite");
    check_enum(co::EdsDataKind::Real, "Real");
    check_enum(co::PdoDecodeStatus::Partial, "Partial");
    check_enum(co::SdoEventKind::CompletedWrite, "CompletedWrite");
    check_enum(co::EdsObjectType::Var, "Var");
    check_enum(co::EdsObjectType::Record, "Record");
    CO_CHECK(co::eds_data_type(0x0006U).bits == 16U);
    CO_CHECK(co::eds_data_type(0x0004U).signed_value);
    CO_CHECK(co::eds_data_type(0x9999U).kind == co::EdsDataKind::Unknown);
    CO_CHECK(co::parse_eds_access("rww") == co::EdsAccess::ReadWriteOutput);
    CO_CHECK(co::parse_eds_access("RW") == co::EdsAccess::ReadWrite);

    co::PdoSignal signal{};
    signal.index = 0x2000U;
    signal.bits = 32U;
    signal.raw = 42U;
    signal.kind = co::EdsDataKind::Unsigned;
    // @scenario canopen/core#Value round-trip
    const nlohmann::json signal_json = signal;
    co::PdoSignal signal_back{};
    co::from_json(signal_json, signal_back);
    CO_CHECK(signal_back.index == 0x2000U);
    CO_CHECK(signal_back.raw == 42U);
    CO_CHECK(signal_back.kind == co::EdsDataKind::Unsigned);

    co::PdoDecodeResult result{};
    result.status = co::PdoDecodeStatus::Ok;
    result.count = 1U;
    result.signals[0] = signal;
    const nlohmann::json result_json = result;
    co::PdoDecodeResult result_back{};
    co::from_json(result_json, result_back);
    CO_CHECK(result_back.status == co::PdoDecodeStatus::Ok);
    CO_CHECK(result_back.count == 1U && result_back.signals[0].index == 0x2000U);

    co::SdoEvent event{};
    event.kind = co::SdoEventKind::CompletedWrite;
    event.index = 0x2000U;
    event.size = 4U;
    const nlohmann::json event_json = event;
    co::SdoEvent event_back{};
    co::from_json(event_json, event_back);
    CO_CHECK(event_back.kind == co::SdoEventKind::CompletedWrite);
    CO_CHECK(event_back.index == 0x2000U && event_back.size == 4U);

    co::SdoCompletedWrite write{};
    write.index = 0x2001U;
    write.size = 1U;
    write.data[0] = 0x2AU;
    const nlohmann::json write_json = write;
    co::SdoCompletedWrite write_back{};
    co::from_json(write_json, write_back);
    CO_CHECK(write_back.index == 0x2001U);
    CO_CHECK(write_back.size == 1U && write_back.data[0] == 0x2AU);

    co::CobIdRoute route{};
    route.slot = 7U;
    route.node_id = 2U;
    route.service = co::CoService::Tpdo;
    const nlohmann::json route_json = route;
    co::CobIdRoute route_back{};
    co::from_json(route_json, route_back);
    CO_CHECK(route_back.slot == 7U && route_back.service == co::CoService::Tpdo);

    co::CobIdConflict conflict{};
    conflict.channel_id = 1U;
    conflict.can_id = 0x302U;
    const nlohmann::json conflict_json = conflict;
    co::CobIdConflict conflict_back{};
    co::from_json(conflict_json, conflict_back);
    CO_CHECK(conflict_back.channel_id == 1U && conflict_back.can_id == 0x302U);
}

void test_eds_parser() {
    auto parsed = co::EdsParser::parse(kEds, "core.eds");
    CO_CHECK(parsed.ok());
    CO_CHECK(parsed.diagnostics.empty());
    if (!parsed.ok()) {
        return;
    }
    const co::EdsDictionary& dictionary = *parsed.dictionary;
    // @scenario canopen/core#Valid dictionary is parsed
    CO_CHECK(dictionary.object_count() >= 8U);
    CO_CHECK(dictionary.source_path() == "core.eds");
    CO_CHECK(dictionary.content_hash() != 0U);
    const co::EdsObject* heartbeat = dictionary.find(0x1017U, 0U);
    CO_CHECK(heartbeat != nullptr);
    if (heartbeat != nullptr) {
        CO_CHECK(heartbeat->data_type == 0x0006U);
        CO_CHECK(heartbeat->default_value.value == 1000U);
    }
    CO_CHECK(!dictionary.mappings().empty());
    CO_CHECK(dictionary.cob_ids().size() == 2U);
    CO_CHECK(co::eds_content_hash("abc") != 0U);

    const auto malformed = co::EdsParser::parse(
        "[2000]\nParameterName=Test\nthis line has no equals\nObjectType=not-a-number\n",
        "bad.eds");
    CO_CHECK(malformed.ok());
    // @scenario canopen/core#Malformed line is diagnosed
    CO_CHECK(malformed.diagnostics.size() >= 2U);
    CO_CHECK(malformed.diagnostics.front().line != 0U);
    CO_CHECK(!malformed.diagnostics.front().message.empty());

    co::EdsLimits tiny{};
    tiny.max_objects = 2U;
    // @scenario canopen/core#Limits are enforced
    CO_CHECK(!co::EdsParser::parse(kEds, "tiny.eds", tiny).ok());

    co::EdsLimits name_limit{};
    name_limit.max_name_bytes = 4U;
    const auto truncated =
        co::EdsParser::parse("[2000]\nParameterName=LongName\n", "name.eds", name_limit);
    CO_CHECK(truncated.ok());
    if (truncated.ok()) {
        const co::EdsObject* object = truncated.dictionary->find(0x2000U, 0U);
        CO_CHECK(object != nullptr && object->name.size() == 4U);
    }
}

void test_eds_parser_edges() {
    // Size and line limits.
    {
        co::EdsLimits limits{};
        limits.max_file_bytes = 4U;
        const auto result = co::EdsParser::parse("[2000]\n", "big.eds", limits);
        CO_CHECK(!result.ok());
        CO_CHECK(!result.diagnostics.empty());
    }
    {
        co::EdsLimits limits{};
        limits.max_line_bytes = 8U;
        const auto result =
            co::EdsParser::parse("[2000]\nParameterName=Long\n", "long.eds", limits);
        CO_CHECK(result.ok());
        CO_CHECK(!result.diagnostics.empty());
    }

    // Invalid numeric fields and a section with every field malformed.
    {
        const auto parsed = co::EdsParser::parse(
            "[2000]\nObjectType=z\nDataType=0x10000\nPDOMapping=z\nSubNumber=300\n"
            "CompactSubObj=300\nDefaultValue=z\n",
            "bad-fields.eds");
        CO_CHECK(parsed.ok());
        CO_CHECK(parsed.diagnostics.size() >= 4U);
    }

    // Section spellings: subindex, case-insensitive separator, too-short and
    // out-of-range indices, and invalid subindex text.
    {
        const auto parsed = co::EdsParser::parse(
            "[2000sub1]\nParameterName=Sub\n\n[2001SUB2]\nParameterName=Upper\n\n"
            "[20]\nParameterName=Short\n\n[2002subxyz]\nParameterName=BadSub\n\n"
            "[10000]\nParameterName=TooBig\n",
            "sections.eds");
        CO_CHECK(parsed.ok());
        if (parsed.ok()) {
            CO_CHECK(parsed.dictionary->find(0x2000U, 1U) != nullptr);
            CO_CHECK(parsed.dictionary->find(0x2001U, 2U) != nullptr);
            CO_CHECK(parsed.dictionary->find(0x2002U, 0U) == nullptr);
        }
    }
}

void test_eds_parser_values() {
    // $NODEID numeric forms.
    {
        const auto plus = co::EdsParser::parse("[1018]\nCOB-ID=$NODEID+0x80\n", "node-plus.eds");
        CO_CHECK(plus.ok());
        if (plus.ok()) {
            const auto* object = plus.dictionary->find(0x1018U, 0U);
            CO_CHECK(object != nullptr && object->has_cob_id);
            if (object != nullptr) {
                CO_CHECK(object->cob_id.node_relative);
                CO_CHECK(object->cob_id.resolve(5U) == 0x85U);
            }
        }
        const auto bare = co::EdsParser::parse("[1018]\nCOB-ID=$NODEID\n", "node.eds");
        CO_CHECK(bare.ok());
        if (bare.ok()) {
            const auto* object = bare.dictionary->find(0x1018U, 0U);
            CO_CHECK(object != nullptr && object->has_cob_id && object->cob_id.node_relative);
        }
        const auto bad = co::EdsParser::parse("[1018]\nCOB-ID=$NODEID-x\n", "node-bad.eds");
        CO_CHECK(bad.ok());
        if (bad.ok()) {
            const auto* object = bad.dictionary->find(0x1018U, 0U);
            CO_CHECK(object != nullptr && !object->has_cob_id);
        }
    }

    // Special sections are ignored; compact subobjects expand and honour the
    // object budget.
    {
        const auto parsed =
            co::EdsParser::parse("[DeviceInfo]\nVendorName=Acme\n[2000]\nParameterName=Compact\n"
                                 "CompactSubObj=3\n",
                                 "compact.eds");
        CO_CHECK(parsed.ok());
        if (parsed.ok()) {
            CO_CHECK(parsed.dictionary->object_count() >= 3U);
            CO_CHECK(parsed.dictionary->find(0x2000U, 1U) != nullptr);
            CO_CHECK(parsed.dictionary->find(0x2000U, 2U) != nullptr);
        }
        co::EdsLimits limits{};
        limits.max_objects = 2U;
        const auto limited =
            co::EdsParser::parse("[2000]\nCompactSubObj=10\n", "limited.eds", limits);
        CO_CHECK(!limited.ok());
    }
}

void test_eds_parser_load_errors() {
    // File loading errors and diagnostic rendering.
    {
        co::EdsLimits limits{};
        const auto missing = co::EdsParser::load("/tmp/opencode/definitely-absent.eds", limits);
        CO_CHECK(!missing.ok());
        CO_CHECK(!missing.diagnostics.empty());
        const co::EdsDiagnostic zero{0U, "message"};
        const co::EdsDiagnostic seven{7U, "message"};
        CO_CHECK(zero.to_string() == "message");
        CO_CHECK(seven.to_string() == "line 7: message");
        CO_CHECK(!co::to_string(limits).empty());

        // A file larger than the configured budget is rejected before parsing.
        const std::string large = "/tmp/opencode/eds-large-" +
                                  std::to_string(static_cast<long long>(::getpid())) + ".eds";
        {
            std::ofstream output(large, std::ios::binary);
            output << "[2000]\nParameterName=LongEnough\n";
        }
        co::EdsLimits small{};
        small.max_file_bytes = 8U;
        const auto oversized = co::EdsParser::load(large, small);
        CO_CHECK(!oversized.ok());
        CO_CHECK(!oversized.diagnostics.empty());
        std::error_code remove_error;
        static_cast<void>(std::filesystem::remove(large, remove_error));
    }
}

void test_eds_parser_misc() {
    // $NODEID with no offset digits or an invalid hex offset leaves the
    // numeric field unset; a bare $NODEID is a valid node-relative value.
    {
        const auto parsed =
            co::EdsParser::parse("[1018]\nCOB-ID=$NODEID+\n[1019]\nCOB-ID=$NODEID+0xZZ\n"
                                 "[101A]\nDefaultValue=$NODEID\n",
                                 "node-forms.eds");
        CO_CHECK(parsed.ok());
        if (parsed.ok()) {
            const auto* first = parsed.dictionary->find(0x1018U, 0U);
            const auto* second = parsed.dictionary->find(0x1019U, 0U);
            const auto* third = parsed.dictionary->find(0x101AU, 0U);
            CO_CHECK(first != nullptr && !first->has_cob_id);
            CO_CHECK(second != nullptr && !second->has_cob_id);
            CO_CHECK(third != nullptr && third->has_default && third->default_value.node_relative);
        }
    }

    // PDO defaults skip disabled and out-of-range COB-IDs.
    {
        const auto dictionary = co::EdsParser::parse(
            "[1800sub1]\nCOB-ID=0x80000202\n[1801sub1]\nCOB-ID=$NODEID+0x800\n",
            "pdo-defaults.eds");
        CO_CHECK(dictionary.ok());
        if (dictionary.ok()) {
            co::PdoConfigTracker tracker{};
            tracker.init(*dictionary.dictionary, 2U);
            CO_CHECK(tracker.current().tpdo_cob[0] == 0U);
            CO_CHECK(tracker.current().tpdo_cob[1] == 0x282U);
        }
    }

    // Empty numeric fields, unknown object types/keys and malformed sections
    // stay diagnostics instead of aborting the parse.
    {
        const auto parsed = co::EdsParser::parse(
            "[2000]\nObjectType=\n[2001]\nObjectType=5\n[2002]\nUnknownKey=value\n"
            "[2000sub]\nParameterName=EmptySub\n[abc]\nParameterName=NoIndex\n"
            "[2003]\nParameterName=Trim\t\n",
            "edges.eds");
        CO_CHECK(parsed.ok());
        if (parsed.ok()) {
            const auto* unknown_type = parsed.dictionary->find(0x2001U, 0U);
            CO_CHECK(unknown_type != nullptr && unknown_type->type == co::EdsObjectType::Unknown);
            const auto* trimmed = parsed.dictionary->find(0x2003U, 0U);
            CO_CHECK(trimmed != nullptr && trimmed->name == "Trim");
        }
        co::EdsLimits limits{};
        const auto directory = co::EdsParser::load("/tmp/opencode", limits);
        CO_CHECK(!directory.ok());
    }
}

void test_pdo_unpack() {
    auto dictionary = make_dictionary();
    CO_CHECK(dictionary != nullptr);
    if (dictionary == nullptr) {
        return;
    }
    co::EdsPdoMapping mapping{};
    mapping.count = 4U;
    mapping.entries[0] = {0x2000U, 0U, 32U};
    mapping.entries[1] = {0x2001U, 0U, 16U};
    mapping.entries[2] = {0x2002U, 0U, 32U};
    mapping.entries[3] = {0x2003U, 0U, 16U};

    const float real = 1.5F;
    const std::uint32_t real_bits = std::bit_cast<std::uint32_t>(real);
    auto message = make_message(0x182U, {
                                            0x78U,
                                            0x56U,
                                            0x34U,
                                            0x12U,
                                            0x01U,
                                            0x80U,
                                            static_cast<std::uint8_t>(real_bits & 0xFFU),
                                            static_cast<std::uint8_t>((real_bits >> 8U) & 0xFFU),
                                            static_cast<std::uint8_t>((real_bits >> 16U) & 0xFFU),
                                            static_cast<std::uint8_t>((real_bits >> 24U) & 0xFFU),
                                            'O',
                                            'K',
                                        });
    const auto decoded = co::decode_pdo(message, mapping, dictionary.get());
    const auto decoded_again = co::decode_pdo(message, mapping, dictionary.get());
    // @scenario canopen/core#Deterministic decode
    CO_CHECK(decoded.status == decoded_again.status);
    CO_CHECK(decoded.count == decoded_again.count);
    CO_CHECK(decoded.signals[0].raw == decoded_again.signals[0].raw);
    // @scenario canopen/core#Byte-aligned signals
    CO_CHECK(decoded.status == co::PdoDecodeStatus::Ok);
    CO_CHECK(decoded.count == 4U);
    if (decoded.count == 4U) {
        CO_CHECK(decoded.signals[1].bits == 16U);
        CO_CHECK(decoded.signals[3].bits == 16U);
        CO_CHECK(decoded.signals[0].raw == 0x12345678U);
        CO_CHECK(decoded.signals[1].signed_value == -32767);
        CO_CHECK(decoded.signals[2].kind == co::EdsDataKind::Real);
        CO_CHECK(decoded.signals[2].real > 1.49 && decoded.signals[2].real < 1.51);
        CO_CHECK(decoded.signals[3].string_value);
        CO_CHECK(decoded.signals[3].byte_count == 2U);
        CO_CHECK(decoded.signals[3].bytes[0] == 'O' && decoded.signals[3].bytes[1] == 'K');
    }

    co::EdsPdoMapping packed{};
    packed.count = 2U;
    packed.entries[0] = {0x2000U, 0U, 12U};
    packed.entries[1] = {0x2001U, 0U, 12U};
    const std::uint32_t packed_value = 0xABCU | (0x123U << 12U);
    auto packed_message =
        make_message(0x182U, {
                                 static_cast<std::uint8_t>(packed_value & 0xFFU),
                                 static_cast<std::uint8_t>((packed_value >> 8U) & 0xFFU),
                                 static_cast<std::uint8_t>((packed_value >> 16U) & 0xFFU),
                             });
    const auto packed_result = co::decode_pdo(packed_message, packed, dictionary.get());
    // @scenario canopen/core#Bit-packed signal
    CO_CHECK(packed_result.status == co::PdoDecodeStatus::Ok);
    CO_CHECK(packed_result.count == 2U);
    if (packed_result.count == 2U) {
        CO_CHECK((packed_result.signals[0].raw & 0xFFFU) == 0xABCU);
        CO_CHECK((packed_result.signals[1].raw & 0xFFFU) == 0x123U);
    }

    co::EdsPdoMapping unknown{};
    unknown.count = 1U;
    unknown.entries[0] = {0x9999U, 0U, 8U};
    const auto unknown_result =
        co::decode_pdo(make_message(0x182U, {0x01U}), unknown, dictionary.get());
    // @scenario canopen/core#Unknown mapped object
    CO_CHECK(unknown_result.status == co::PdoDecodeStatus::UnknownObject);
    CO_CHECK(unknown_result.count == 1U && unknown_result.signals[0].unknown_object);

    co::EdsPdoMapping partial{};
    partial.count = 1U;
    partial.entries[0] = {0x2000U, 0U, 64U};
    const auto partial_result =
        co::decode_pdo(make_message(0x182U, {0x01U}), partial, dictionary.get());
    // @scenario canopen/core#Payload shorter than mapping
    CO_CHECK(partial_result.status == co::PdoDecodeStatus::Partial);
    CO_CHECK(partial_result.count == 0U);
}

void check_interleaved_sdo_nodes(co::SdoAssembler& assembler) {
    co::SdoEvent event{};
    // @scenario canopen/core#Interleaved nodes
    assembler.reset();
    CO_CHECK(assembler.feed(make_message(0x602U, {0x21U, 0x00U, 0x20U, 0x00U, 0x0AU, 0U, 0U, 0U}),
                            false, 0U, event));
    CO_CHECK(assembler.feed(make_message(0x603U, {0x21U, 0x01U, 0x20U, 0x00U, 0x05U, 0U, 0U, 0U}),
                            false, 0U, event));
    CO_CHECK(assembler.active_assemblies() == 2U);
    CO_CHECK(assembler.feed(make_message(0x602U, {0x02U, 1U, 2U, 3U, 4U, 5U, 6U, 7U}), false, 1U,
                            event));
    CO_CHECK(assembler.feed(make_message(0x603U, {0x00U, 11U, 12U, 13U, 14U, 15U, 0U, 0U}), false,
                            1U, event));
    CO_CHECK(assembler.feed(make_message(0x602U, {0x00U, 8U, 9U, 10U, 0U, 0U, 0U, 0U}), false, 2U,
                            event));
    CO_CHECK(event.kind == co::SdoEventKind::DownloadSegment && event.last);
    CO_CHECK(assembler.feed(make_message(0x582U, {0x60U, 0x00U, 0x20U, 0x00U}), true, 3U, event));
    CO_CHECK(assembler.feed(make_message(0x583U, {0x60U, 0x01U, 0x20U, 0x00U}), true, 3U, event));
    const auto first_write = assembler.take_completed();
    const auto second_write = assembler.take_completed();
    CO_CHECK(first_write.has_value() && second_write.has_value());
    if (first_write.has_value()) {
        CO_CHECK(first_write->index == 0x2000U && first_write->size == 10U);
        CO_CHECK(first_write->data[0] == 1U && first_write->data[9] == 10U);
    }
    if (second_write.has_value()) {
        CO_CHECK(second_write->index == 0x2001U && second_write->size == 5U);
        CO_CHECK(second_write->data[0] == 11U && second_write->data[4] == 15U);
    }
}

void test_sdo_assembler() {
    co::SdoAssembler assembler{};
    co::SdoEvent event{};

    auto upload = make_message(0x582U, {0x43U, 0x00U, 0x10U, 0x00U, 0x78U, 0x56U, 0x34U, 0x12U});
    CO_CHECK(assembler.feed(upload, true, 0U, event));
    // @scenario canopen/core#Expedited transfer
    CO_CHECK(event.kind == co::SdoEventKind::UploadResponse);
    CO_CHECK(event.value == 0x12345678U);
    CO_CHECK(event.value_bytes == 4U);

    auto write_request = make_message(0x602U, {0x2FU, 0x00U, 0x20U, 0x00U, 0x2AU, 0U, 0U, 0U});
    CO_CHECK(assembler.feed(write_request, false, 1U, event));
    CO_CHECK(event.kind == co::SdoEventKind::ExpeditedWriteRequest);
    auto write_response = make_message(0x582U, {0x60U, 0x00U, 0x20U, 0x00U, 0U, 0U, 0U, 0U});
    CO_CHECK(assembler.feed(write_response, true, 2U, event));
    CO_CHECK(event.kind == co::SdoEventKind::CompletedWrite);
    CO_CHECK(event.index == 0x2000U && event.subindex == 0U && event.size == 1U);
    const auto completed = assembler.take_completed();
    CO_CHECK(completed.has_value());
    if (completed.has_value()) {
        CO_CHECK(completed->index == 0x2000U && completed->size == 1U);
        CO_CHECK(completed->data[0] == 0x2AU);
    }

    auto abort = make_message(0x582U, {0x80U, 0x00U, 0x20U, 0x00U, 0x00U, 0x00U, 0x02U, 0x06U});
    CO_CHECK(assembler.feed(abort, true, 3U, event));
    // @scenario canopen/core#Abort and timeout
    CO_CHECK(event.kind == co::SdoEventKind::Abort);
    CO_CHECK(event.abort_code == 0x06020000U);
    CO_CHECK(!assembler.take_completed().has_value());

    auto segmented_init = make_message(0x582U, {0x41U, 0x00U, 0x10U, 0x00U, 0x0AU, 0U, 0U, 0U});
    CO_CHECK(assembler.feed(segmented_init, true, 0U, event));
    // @scenario canopen/core#Segmented transfer
    CO_CHECK(event.kind == co::SdoEventKind::UploadResponse && event.segmented);
    CO_CHECK(assembler.active_assemblies() == 1U);
    auto segment_one = make_message(0x582U, {0x02U, 'h', 'e', 'l', 'l', 'o', ' ', 'w'});
    CO_CHECK(assembler.feed(segment_one, true, 1U, event));
    CO_CHECK(event.kind == co::SdoEventKind::UploadSegment && !event.last);
    auto segment_two = make_message(0x582U, {0x00U, 'o', 'r', 'l', 'd', 0U, 0U, 0U});
    CO_CHECK(assembler.feed(segment_two, true, 2U, event));
    CO_CHECK(event.kind == co::SdoEventKind::UploadSegment && event.last);
    CO_CHECK(assembler.active_assemblies() == 0U);

    check_interleaved_sdo_nodes(assembler);

    auto huge = make_message(0x582U, {0x41U, 0x00U, 0x10U, 0x00U, 0x88U, 0x13U, 0U, 0U});
    CO_CHECK(assembler.feed(huge, true, 0U, event));
    // @scenario canopen/core#Oversized transfer
    CO_CHECK(event.kind == co::SdoEventKind::TooLarge);
}

void test_sdo_assembler_edges() {
    co::SdoAssembler assembler{};
    co::SdoEvent event{};

    // Short frames, non-SDO IDs and segment frames without an active assembly.
    CO_CHECK(!assembler.feed(make_message(0x582U, {0x40U, 0U, 0U}), true, 0U, event));
    CO_CHECK(!assembler.feed(make_message(0x582U, {0x00U, 'x', 'y', 'z'}), true, 0U, event));
    CO_CHECK(!assembler.feed(make_message(0x582U, {0x00U, 'x', 'y', 'z'}), false, 0U, event));
    CO_CHECK(assembler.active_assemblies() == 0U);

    // A download response without a pending write is still a valid event.
    CO_CHECK(assembler.feed(make_message(0x582U, {0x60U, 0U, 0x20U, 0U}), true, 0U, event));
    CO_CHECK(event.kind == co::SdoEventKind::DownloadResponse);
    CO_CHECK(!assembler.take_completed().has_value());

    // Unknown response/request command forms are accepted but classify as None.
    CO_CHECK(assembler.feed(make_message(0x582U, {0x20U, 0U, 0x20U, 0U}), true, 0U, event));
    CO_CHECK(event.kind == co::SdoEventKind::None);
    CO_CHECK(!assembler.feed(make_message(0x602U, {0x60U, 0U, 0x20U, 0U}), false, 0U, event));

    // Segmented upload with no declared size: appending past the transfer
    // budget fails with TooLarge and clears the assembly.
    CO_CHECK(assembler.feed(make_message(0x582U, {0x41U, 0U, 0x10U, 0U, 0U, 0U, 0U, 0U}), true, 0U,
                            event));
    CO_CHECK(event.kind == co::SdoEventKind::UploadResponse && event.segmented);
    bool overflowed = false;
    for (std::size_t index = 0U; index < 700U && !overflowed; ++index) {
        if (!assembler.feed(make_message(0x582U, {0x02U, 1U, 2U, 3U, 4U, 5U, 6U, 7U}), true, index,
                            event)) {
            break;
        }
        overflowed = event.kind == co::SdoEventKind::TooLarge;
    }
    CO_CHECK(overflowed);
    CO_CHECK(assembler.active_assemblies() == 0U);

    // A stalled assembly expires and later segments are ignored.
    CO_CHECK(assembler.feed(make_message(0x582U, {0x41U, 0U, 0x10U, 0U, 0U, 0U, 0U, 0U}), true, 0U,
                            event));
    CO_CHECK(assembler.active_assemblies() == 1U);
    assembler.expire(co::SdoAssembler::timeout_ns + 1U);
    CO_CHECK(assembler.active_assemblies() == 0U);
    CO_CHECK(!assembler.take_completed().has_value());
    CO_CHECK(!assembler.feed(make_message(0x582U, {0x00U, 1U, 2U, 3U}), true, 0U, event));

    // A valid segmented upload completes after the expected byte count.
    assembler.reset();
    CO_CHECK(assembler.feed(make_message(0x582U, {0x41U, 0U, 0x10U, 0U, 0x0AU, 0U, 0U, 0U}), true,
                            0U, event));
    CO_CHECK(event.kind == co::SdoEventKind::UploadResponse && event.segmented);
    CO_CHECK(
        assembler.feed(make_message(0x582U, {0x02U, 1U, 2U, 3U, 4U, 5U, 6U, 7U}), true, 1U, event));
    CO_CHECK(event.kind == co::SdoEventKind::UploadSegment && !event.last);
    CO_CHECK(assembler.feed(make_message(0x582U, {0x00U, 8U, 9U, 10U}), true, 2U, event));
    CO_CHECK(event.kind == co::SdoEventKind::UploadSegment && event.last);
    CO_CHECK(assembler.active_assemblies() == 0U);

    // A segmented download request assembles the client bytes and completes on
    // the server acknowledgement.
    assembler.reset();
    CO_CHECK(assembler.feed(make_message(0x602U, {0x21U, 0U, 0x20U, 0U, 0x0AU, 0U, 0U, 0U}), false,
                            0U, event));
    CO_CHECK(event.kind == co::SdoEventKind::SegmentedDownloadRequest && event.segmented);
    CO_CHECK(assembler.feed(make_message(0x602U, {0x02U, 1U, 2U, 3U, 4U, 5U, 6U, 7U}), false, 1U,
                            event));
    CO_CHECK(event.kind == co::SdoEventKind::DownloadSegment && !event.last);
    CO_CHECK(assembler.feed(make_message(0x602U, {0x00U, 8U, 9U, 10U}), false, 2U, event));
    CO_CHECK(event.kind == co::SdoEventKind::DownloadSegment && event.last);
    CO_CHECK(assembler.feed(make_message(0x582U, {0x60U, 0U, 0x20U, 0U}), true, 3U, event));
    CO_CHECK(event.kind == co::SdoEventKind::CompletedWrite);
    const auto download_completed = assembler.take_completed();
    CO_CHECK(download_completed.has_value());
    if (download_completed.has_value()) {
        CO_CHECK(download_completed->size == 10U);
        CO_CHECK(download_completed->data[0] == 1U && download_completed->data[9] == 10U);
    }

    // An abort clears an in-flight transfer.
    assembler.reset();
    CO_CHECK(assembler.feed(make_message(0x602U, {0x21U, 0U, 0x20U, 0U, 0x0AU, 0U, 0U, 0U}), false,
                            0U, event));
    CO_CHECK(
        assembler.feed(make_message(0x602U, {0x80U, 0U, 0x20U, 0U, 0x00U, 0x00U, 0x02U, 0x06U}),
                       false, 1U, event));
    CO_CHECK(event.kind == co::SdoEventKind::Abort);
    CO_CHECK(assembler.active_assemblies() == 0U);

    // Completed-write FIFO overflow reports the drop count and keeps the
    // newest entries.
    assembler.reset();
    for (std::uint32_t index = 0U; index < co::SdoAssembler::completed_capacity + 2U; ++index) {
        const auto write =
            make_message(0x602U, {0x2FU, static_cast<std::uint8_t>(index), 0x20U, 0x00U,
                                  static_cast<std::uint8_t>(index), 0U, 0U, 0U});
        CO_CHECK(assembler.feed(write, false, index, event));
        const auto ack =
            make_message(0x582U, {0x60U, static_cast<std::uint8_t>(index), 0x20U, 0x00U});
        CO_CHECK(assembler.feed(ack, true, index, event));
    }
    CO_CHECK(assembler.completed_dropped() == 2U);
    std::size_t taken = 0U;
    while (assembler.take_completed().has_value()) {
        ++taken;
    }
    CO_CHECK(taken == co::SdoAssembler::completed_capacity);

    assembler.reset();
    CO_CHECK(assembler.active_assemblies() == 0U);
    CO_CHECK(assembler.completed_dropped() == 2U);
}

void test_cob_id_router() {
    auto dictionary = make_dictionary();
    CO_CHECK(dictionary != nullptr);
    if (dictionary == nullptr) {
        return;
    }
    co::CobIdBinding binding{};
    binding.slot = 7U;
    binding.channel_id = 1U;
    binding.node_id = 2U;
    binding.dictionary = dictionary.get();
    std::array<co::CobIdBinding, 1> bindings{binding};
    co::CobIdRouter router{};
    router.rebuild(bindings);

    const auto tpdo = router.lookup(1U, 0x302U, false);
    // @scenario canopen/core#Custom route
    CO_CHECK(tpdo.has_value());
    if (tpdo.has_value()) {
        CO_CHECK(tpdo->service == co::CoService::Tpdo);
        CO_CHECK(tpdo->pdo == 1U && tpdo->custom);
        CO_CHECK(tpdo->slot == 7U);
    }
    CO_CHECK(!router.lookup(1U, 0x182U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x202U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x082U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x582U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x602U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x702U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x000U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x080U, false).has_value());
    CO_CHECK(router.lookup(1U, 0x100U, false).has_value());
    // @scenario canopen/core#Extended identifier
    CO_CHECK(!router.lookup(1U, 0x302U, true).has_value());
    CO_CHECK(!router.lookup(2U, 0x302U, false).has_value());

    co::CobIdBinding other{};
    other.slot = 8U;
    other.channel_id = 1U;
    other.node_id = 2U;
    other.dictionary = dictionary.get();
    std::array<co::CobIdBinding, 2> conflicting{binding, other};
    router.rebuild(conflicting);
    // @scenario canopen/core#Conflict
    CO_CHECK(!router.conflicts().empty());
    bool conflict_found = false;
    for (const auto& conflict : router.conflicts()) {
        if (conflict.can_id == 0x302U) {
            conflict_found = true;
            CO_CHECK(conflict.kept_slot == 7U);
            CO_CHECK(conflict.rejected_slot == 8U);
        }
    }
    CO_CHECK(conflict_found);
    const auto kept = router.lookup(1U, 0x302U, false);
    CO_CHECK(kept.has_value() && kept->slot == 7U);

    auto plain =
        co::EdsParser::parse("[2000]\nParameterName=Plain\nDataType=0x0007\n", "plain.eds");
    CO_CHECK(plain.ok());
    if (plain.ok()) {
        co::CobIdBinding default_binding{};
        default_binding.slot = 9U;
        default_binding.channel_id = 1U;
        default_binding.node_id = 2U;
        default_binding.dictionary = plain.dictionary.get();
        std::array<co::CobIdBinding, 1> defaults{default_binding};
        router.rebuild(defaults);
        const auto default_tpdo = router.lookup(1U, 0x182U, false);
        // @scenario canopen/core#Default route
        CO_CHECK(default_tpdo.has_value());
        if (default_tpdo.has_value()) {
            CO_CHECK(default_tpdo->service == co::CoService::Tpdo);
            CO_CHECK(default_tpdo->pdo == 1U && !default_tpdo->custom);
        }
    }

    // Erase and clear the public route table (change raise-aggregate-coverage).
    router.erase_route(1U, 0x302U);
    CO_CHECK(!router.lookup(1U, 0x302U, false).has_value());
    router.clear();
    CO_CHECK(router.conflicts().empty());
    CO_CHECK(!router.lookup(1U, 0x202U, false).has_value());

    // Dynamic set_route conflict/range handling and duplicate rebuilds.
    {
        co::CobIdRouter dynamic{};
        co::CobIdRoute first{};
        first.slot = 1U;
        first.service = co::CoService::Tpdo;
        first.pdo = 1U;
        dynamic.set_route(1U, 0x300U, first);
        CO_CHECK(dynamic.lookup(1U, 0x300U, false).has_value());
        co::CobIdRoute second = first;
        second.slot = 2U;
        dynamic.set_route(1U, 0x300U, second);
        CO_CHECK(!dynamic.conflicts().empty());
        dynamic.set_route(1U, 0x800U, first);
        dynamic.erase_route(1U, 0x800U);
        dynamic.erase_route(1U, 0x300U);
        CO_CHECK(!dynamic.lookup(1U, 0x300U, false).has_value());
        dynamic.clear();
        CO_CHECK(dynamic.to_string().find("routes=0") != std::string::npos);

        std::array<co::CobIdBinding, 2> duplicate{binding, binding};
        dynamic.rebuild(duplicate);
        CO_CHECK(dynamic.conflicts().empty());
    }
}

void test_protocol_decoders() {
    // @scenario canopen/core#NMT command round-trip
    check_enum(co::NmtCommand::Start, "Start");
    check_enum(co::NmtCommand::Stop, "Stop");
    check_enum(co::NmtCommand::PreOperational, "PreOperational");
    check_enum(co::NmtCommand::ResetNode, "ResetNode");
    check_enum(co::NmtCommand::ResetCommunication, "ResetCommunication");
    check_enum(co::NmtCommand::Unknown, "Unknown");

    auto command = co::decode_nmt_command(make_message(0x000U, {1U, 0U}));
    // @scenario canopen/core#NMT command
    CO_CHECK(command.has_value());
    if (command.has_value()) {
        CO_CHECK(command->command == co::NmtCommand::Start);
        CO_CHECK(command->target == 0U);
        CO_CHECK(command->resulting_state == co::NmtState::Operational);
        CO_CHECK(!command->to_string().empty());
        const nlohmann::json encoded = *command;
        co::NmtCommandEvent decoded{};
        co::from_json(encoded, decoded);
        CO_CHECK(decoded.command == command->command);
        CO_CHECK(decoded.target == command->target);
        CO_CHECK(decoded.resulting_state == command->resulting_state);
        co::NmtCommandEvent untouched = *command;
        co::from_json(nlohmann::json{123}, untouched);
        CO_CHECK(untouched.command == command->command);
    }
    const auto stop = co::decode_nmt_command(make_message(0x000U, {2U, 7U}));
    CO_CHECK(stop.has_value() && stop->command == co::NmtCommand::Stop && stop->target == 7U);
    const auto pre = co::decode_nmt_command(make_message(0x000U, {0x80U, 0U}));
    CO_CHECK(pre.has_value() && pre->command == co::NmtCommand::PreOperational &&
             pre->resulting_state == co::NmtState::PreOperational);
    const auto reset = co::decode_nmt_command(make_message(0x000U, {0x81U, 0U}));
    CO_CHECK(reset.has_value() && reset->command == co::NmtCommand::ResetNode);
    CO_CHECK(!co::decode_nmt_command(make_message(0x001U, {1U, 0U})).has_value());
    CO_CHECK(!co::decode_nmt_command(make_message(0x000U, {1U})).has_value());

    auto heartbeat = co::decode_heartbeat(make_message(0x702U, {5U}));
    // @scenario canopen/core#Heartbeat
    CO_CHECK(heartbeat.has_value());
    if (heartbeat.has_value()) {
        CO_CHECK(heartbeat->node_id == 2U);
        CO_CHECK(heartbeat->state == co::NmtState::Operational);
        CO_CHECK(!heartbeat->boot_up);
        // @scenario canopen/core#Event round-trip
        const nlohmann::json encoded = *heartbeat;
        co::HeartbeatEvent decoded{};
        co::from_json(encoded, decoded);
        CO_CHECK(decoded.node_id == heartbeat->node_id);
        CO_CHECK(decoded.state == heartbeat->state);
        CO_CHECK(!decoded.to_string().empty());
    }
    const auto boot = co::decode_heartbeat(make_message(0x702U, {0U}));
    // @scenario canopen/core#Boot-up
    CO_CHECK(boot.has_value() && boot->boot_up && boot->state == co::NmtState::BootUp);
    CO_CHECK(!co::decode_heartbeat(make_message(0x700U, {5U})).has_value());

    auto emcy = co::decode_emcy(make_message(0x082U, {0x00U, 0x10U, 0x01U, 1U, 2U, 3U, 4U, 5U}));
    // @scenario canopen/core#EMCY
    CO_CHECK(emcy.has_value());
    if (emcy.has_value()) {
        CO_CHECK(emcy->node_id == 2U);
        CO_CHECK(emcy->error_code == 0x1000U);
        CO_CHECK(emcy->error_register == 0x01U);
        CO_CHECK(emcy->producer_size == 5U);
        CO_CHECK(emcy->producer_data[0] == 1U && emcy->producer_data[4] == 5U);
        CO_CHECK(!emcy->to_string().empty());
        const nlohmann::json encoded = *emcy;
        co::EmcyEvent decoded{};
        co::from_json(encoded, decoded);
        CO_CHECK(decoded.node_id == emcy->node_id);
        CO_CHECK(decoded.error_code == emcy->error_code);
        CO_CHECK(decoded.error_register == emcy->error_register);
        CO_CHECK(decoded.producer_size == emcy->producer_size);
        CO_CHECK(decoded.producer_data[0] == 1U && decoded.producer_data[4] == 5U);
        co::EmcyEvent untouched = *emcy;
        co::from_json(nlohmann::json{123}, untouched);
        CO_CHECK(untouched.error_code == emcy->error_code);
    }
    // @scenario canopen/core#SYNC is not EMCY
    CO_CHECK(!co::decode_emcy(make_message(0x080U, {0U, 0U, 0U})).has_value());

    // @scenario canopen/core#Known EMCY code
    CO_CHECK(co::emcy_code_name(0x1000U) == "Generic error");
    // @scenario canopen/core#Unknown EMCY code
    CO_CHECK(co::emcy_code_name(0x1234U).empty());
    // @scenario canopen/core#Known abort code
    CO_CHECK(co::sdo_abort_code_name(0x06020000U) == "object does not exist");
    // @scenario canopen/core#Unknown abort code
    CO_CHECK(co::sdo_abort_code_name(0x12345678U) == "unknown abort");

    const auto dictionary = make_dictionary();
    CO_CHECK(dictionary != nullptr);
    if (dictionary != nullptr) {
        CO_CHECK(co::heartbeat_timeout_ns(*dictionary) == 3'000'000'000ULL);
    }
    co::EdsDictionary empty{};
    CO_CHECK(co::heartbeat_timeout_ns(empty) == 3'000'000'000ULL);

    CO_CHECK(co::nmt_state_from_byte(0U) == co::NmtState::BootUp);
    CO_CHECK(co::nmt_state_from_byte(4U) == co::NmtState::Stopped);
    CO_CHECK(co::nmt_state_from_byte(5U) == co::NmtState::Operational);
    CO_CHECK(co::nmt_state_from_byte(127U) == co::NmtState::PreOperational);
    CO_CHECK(co::nmt_state_from_byte(3U) == co::NmtState::Unknown);
}

void test_pdo_config() {
    const auto dictionary = make_dictionary();
    CO_CHECK(dictionary != nullptr);
    if (dictionary == nullptr) {
        return;
    }

    co::PdoConfigTracker tracker;
    tracker.init(*dictionary, 2U);
    CO_CHECK(tracker.initialized());
    const co::PdoConfig& initial = tracker.current();
    CO_CHECK(initial.valid);
    CO_CHECK(initial.epoch == 0U);
    CO_CHECK(initial.tpdo_cob[0] == 0x302U);
    CO_CHECK(initial.rpdo_cob[0] == 0x202U);
    CO_CHECK(initial.tpdo[0].count == 3U);
    CO_CHECK(initial.tpdo[0].entries[0].index == 0x2000U);

    const auto plain =
        co::EdsParser::parse("[2000]\nParameterName=Plain\nDataType=0x0007\n", "plain.eds");
    CO_CHECK(plain.ok());
    if (plain.ok()) {
        co::PdoConfigTracker default_tracker;
        default_tracker.init(*plain.dictionary, 2U);
        // @scenario canopen/core#Defaults come from the dictionary
        CO_CHECK(default_tracker.current().tpdo_cob[0] == 0x182U);
        CO_CHECK(default_tracker.current().rpdo_cob[0] == 0x202U);
    }

    const std::array<std::uint8_t, 4> mapping{0x20U, 0x00U, 0x00U, 0x20U};
    const auto mapping_write = tracker.apply_write(0x1A00U, 1U, mapping.data(), mapping.size());
    // @scenario canopen/core#Mapping write changes the active mapping
    CO_CHECK(mapping_write.changed);
    CO_CHECK(mapping_write.epoch == 1U);
    CO_CHECK(tracker.current().tpdo[0].entries[0].index == 0x2000U);
    CO_CHECK(tracker.current().tpdo[0].entries[0].bits == 32U);

    const std::array<std::uint8_t, 4> cob{0x23U, 0x01U, 0x00U, 0x00U};
    const auto cob_write = tracker.apply_write(0x1800U, 1U, cob.data(), cob.size());
    // @scenario canopen/core#COB-ID write changes the route
    CO_CHECK(cob_write.changed && cob_write.cob_changed);
    CO_CHECK(cob_write.transmit && cob_write.pdo == 1U);
    CO_CHECK(cob_write.old_cob == 0x302U && cob_write.new_cob == 0x123U);
    CO_CHECK(!cob_write.disabled);
    CO_CHECK(tracker.current().tpdo_cob[0] == 0x123U);
    CO_CHECK(tracker.current_epoch() == 2U);

    const std::array<std::uint8_t, 4> disabled{0x00U, 0x00U, 0x00U, 0x80U};
    const auto disabled_write = tracker.apply_write(0x1800U, 1U, disabled.data(), disabled.size());
    // @scenario canopen/core#Disabled COB-ID
    CO_CHECK(disabled_write.changed && disabled_write.disabled);
    CO_CHECK(disabled_write.new_cob == 0U);
    CO_CHECK(tracker.current().tpdo_cob[0] == 0U);

    const std::uint32_t before = tracker.current_epoch();
    const std::array<std::uint8_t, 3> short_data{1U, 2U, 3U};
    // @scenario canopen/core#Rejected write keeps the configuration
    CO_CHECK(!tracker.apply_write(0x1A00U, 1U, short_data.data(), short_data.size()).changed);
    CO_CHECK(!tracker.apply_write(0x9999U, 1U, cob.data(), cob.size()).changed);
    CO_CHECK(!tracker.apply_write(0x1A00U, 0U, cob.data(), cob.size()).changed);
    CO_CHECK(!tracker.apply_write(0x1A00U, 9U, cob.data(), cob.size()).changed);
    CO_CHECK(tracker.current_epoch() == before);

    const std::array<std::uint8_t, 4> too_wide{0x00U, 0x08U, 0x00U, 0x00U};
    CO_CHECK(!tracker.apply_write(0x1800U, 1U, too_wide.data(), too_wide.size()).changed);
    CO_CHECK(tracker.current_epoch() == before);

    // Out-of-range PDO slots, wrong subindexes, null data and an uninitialised
    // tracker leave the configuration untouched.
    CO_CHECK(!tracker.apply_write(0x1A05U, 1U, cob.data(), cob.size()).changed);
    CO_CHECK(!tracker.apply_write(0x1805U, 1U, cob.data(), cob.size()).changed);
    CO_CHECK(!tracker.apply_write(0x1800U, 2U, cob.data(), cob.size()).changed);
    CO_CHECK(!tracker.apply_write(0x1A00U, 1U, nullptr, 4U).changed);
    co::PdoConfigTracker uninitialised{};
    CO_CHECK(!uninitialised.initialized());
    CO_CHECK(!uninitialised.apply_write(0x1A00U, 1U, cob.data(), cob.size()).changed);
    CO_CHECK(uninitialised.current_epoch() == 0U);

    // RPDO mapping and COB-ID writes take the receive branch.
    const std::array<std::uint8_t, 4> rpdo_cob{0x02U, 0x02U, 0x00U, 0x00U};
    const auto rpdo_write = tracker.apply_write(0x1400U, 1U, rpdo_cob.data(), rpdo_cob.size());
    CO_CHECK(rpdo_write.changed && rpdo_write.cob_changed && !rpdo_write.transmit);
    const auto rpdo_mapping = tracker.apply_write(0x1600U, 1U, mapping.data(), mapping.size());
    CO_CHECK(rpdo_mapping.changed);
    CO_CHECK(tracker.current().rpdo[0].entries[0].bits == 32U);

    // @scenario canopen/core#Configuration round-trip
    const nlohmann::json encoded = tracker.current();
    co::PdoConfig decoded{};
    co::from_json(encoded, decoded);
    CO_CHECK(decoded.epoch == tracker.current().epoch);
    CO_CHECK(decoded.valid == tracker.current().valid);
    CO_CHECK(decoded.tpdo_cob[0] == tracker.current().tpdo_cob[0]);
    CO_CHECK(decoded.rpdo_cob[0] == tracker.current().rpdo_cob[0]);
    CO_CHECK(decoded.tpdo[0].count == tracker.current().tpdo[0].count);
    CO_CHECK(decoded.tpdo[0].entries[0].index == tracker.current().tpdo[0].entries[0].index);
    CO_CHECK(!tracker.to_string().empty());
    CO_CHECK(tracker.to_string().find("node=2") != std::string::npos);
    CO_CHECK(tracker.to_string().find("epoch=") != std::string::npos);
    co::PdoConfig untouched{};
    co::from_json(nlohmann::json{123}, untouched);
    CO_CHECK(untouched.epoch == 0U);
    CO_CHECK(!co::PdoConfigWrite{}.to_string().empty());
}

void monitor_check_decoding(co::Monitor& monitor) {
    auto result = monitor.feed(make_message(0x000U, {1U, 0U}), 0U);
    CO_CHECK(result.routed && result.service == co::CoService::Nmt);
    CO_CHECK(result.nmt.has_value() && result.nmt->command == co::NmtCommand::Start);
    result = monitor.feed(make_message(0x702U, {5U}), 0U);
    CO_CHECK(result.heartbeat.has_value() && result.heartbeat->node_id == 2U);
    result = monitor.feed(make_message(0x082U, {0x00U, 0x10U, 0x01U, 0U, 0U, 0U, 0U, 0U}), 0U);
    CO_CHECK(result.emcy.has_value() && result.emcy->error_code == 0x1000U);
    result = monitor.feed(make_message(0x555U, {0U}), 0U);
    // @scenario canopen/core#Unrouted frame
    CO_CHECK(!result.routed && result.slot == co::MonitorFrameResult::no_route);
    CO_CHECK(!co::MonitorFrameResult{}.to_string().empty());

    allocation_counter_arm();
    for (std::uint64_t index = 0U; index < 64U; ++index) {
        static_cast<void>(monitor.feed(make_message(0x302U, {0U, 1U, 2U, 3U}), index));
    }
    // @scenario canopen/core#Frame-rate storage
    CO_CHECK(allocation_counter_disarm() == 0U);
}

void monitor_check_remap(co::Monitor& monitor) {
    static_cast<void>(monitor.feed(
        make_message(0x602U, {0x23U, 0x00U, 0x1AU, 0x01U, 0x20U, 0x00U, 0x00U, 0x20U}), 0U));
    auto result =
        monitor.feed(make_message(0x582U, {0x60U, 0x00U, 0x1AU, 0x01U, 0U, 0U, 0U, 0U}), 1U);
    CO_CHECK(result.config_changed);
    CO_CHECK(result.epoch == 1U);
    CO_CHECK(result.completed_write.has_value());
    if (result.completed_write.has_value()) {
        CO_CHECK(result.completed_write->index == 0x1A00U);
        CO_CHECK(result.completed_write->size == 4U);
        CO_CHECK(!result.completed_write->to_string().empty());
    }
    CO_CHECK(monitor.config(0U) != nullptr);
    if (monitor.config(0U) != nullptr) {
        CO_CHECK(monitor.config(0U)->tpdo[0].entries[0].index == 0x2000U);
    }
    const auto remapped = monitor.feed(make_message(0x302U, {0U, 1U, 2U, 3U}), 2U);
    // @scenario canopen/core#Sequential remap
    CO_CHECK(remapped.routed && remapped.epoch == 1U);
    CO_CHECK(remapped.service == co::CoService::Tpdo && remapped.pdo == 1U);

    static_cast<void>(monitor.feed(
        make_message(0x602U, {0x23U, 0x00U, 0x18U, 0x01U, 0x23U, 0x01U, 0x00U, 0x00U}), 2U));
    static_cast<void>(
        monitor.feed(make_message(0x582U, {0x60U, 0x00U, 0x18U, 0x01U, 0U, 0U, 0U, 0U}), 3U));
    CO_CHECK(monitor.router().lookup(1U, 0x123U, false).has_value());
    CO_CHECK(!monitor.router().lookup(1U, 0x302U, false).has_value());

    static_cast<void>(monitor.feed(
        make_message(0x602U, {0x23U, 0x00U, 0x18U, 0x01U, 0x23U, 0x01U, 0x00U, 0x80U}), 4U));
    static_cast<void>(
        monitor.feed(make_message(0x582U, {0x60U, 0x00U, 0x18U, 0x01U, 0U, 0U, 0U, 0U}), 5U));
    CO_CHECK(!monitor.router().lookup(1U, 0x123U, false).has_value());
    if (monitor.config(0U) != nullptr) {
        CO_CHECK(monitor.config(0U)->tpdo_cob[0] == 0U);
    }

    CO_CHECK(monitor.feed(make_message(0x582U, {0x41U, 0x00U, 0x10U, 0x00U, 0x0AU, 0U, 0U, 0U}), 6U)
                 .routed);
    CO_CHECK(monitor.feed(make_message(0x583U, {0x41U, 0x00U, 0x10U, 0x00U, 0x0AU, 0U, 0U, 0U}), 6U)
                 .routed);
    CO_CHECK(monitor.active_assemblies() == 2U);
    CO_CHECK(monitor.feed(make_message(0x582U, {0x00U, 0U, 0U, 0U, 0U, 0U, 0U, 0U}), 7U).routed);
    CO_CHECK(monitor.feed(make_message(0x583U, {0x00U, 0U, 0U, 0U, 0U, 0U, 0U, 0U}), 7U).routed);
    CO_CHECK(monitor.active_assemblies() == 0U);

    // Interleaved configuration: node 3 remaps independently of node 2.
    const std::uint8_t node2_epoch = monitor.config(0U) != nullptr ? monitor.config(0U)->epoch : 0U;
    static_cast<void>(monitor.feed(
        make_message(0x603U, {0x23U, 0x00U, 0x18U, 0x01U, 0x33U, 0x01U, 0x00U, 0x00U}), 7U));
    static_cast<void>(
        monitor.feed(make_message(0x583U, {0x60U, 0x00U, 0x18U, 0x01U, 0U, 0U, 0U, 0U}), 7U));
    // @scenario canopen/core#Monitor advances interleaved nodes independently
    CO_CHECK(monitor.config(1U) != nullptr && monitor.config(1U)->tpdo_cob[0] == 0x133U);
    CO_CHECK(monitor.config(0U) != nullptr && monitor.config(0U)->epoch == node2_epoch);
    CO_CHECK(monitor.to_string().find("epoch=") != std::string::npos);
}

void monitor_check_expiry(co::Monitor& monitor) {
    CO_CHECK(monitor.feed(make_message(0x602U, {0x21U, 0x00U, 0x20U, 0x00U, 0x0AU, 0U, 0U, 0U}), 8U)
                 .routed);
    CO_CHECK(monitor.active_assemblies() == 1U);
    monitor.expire(8U + co::SdoAssembler::timeout_ns + 1U);
    CO_CHECK(monitor.active_assemblies() == 0U);
    const auto late =
        monitor.feed(make_message(0x582U, {0x60U, 0x00U, 0x20U, 0x00U, 0U, 0U, 0U, 0U}), 9U);
    // @scenario canopen/core#Expired assembly
    CO_CHECK(late.routed && !late.completed_write.has_value());
}

void monitor_check_rebuild(co::Monitor& monitor, std::span<const co::CobIdBinding> bindings) {
    const std::uint8_t epoch = monitor.config(0U) != nullptr ? monitor.config(0U)->epoch : 0xFFU;
    monitor.rebuild(bindings);
    // @scenario canopen/core#Binding rebuild
    CO_CHECK(monitor.config(1U) == nullptr);
    CO_CHECK(monitor.config(0U) != nullptr && monitor.config(0U)->epoch == epoch);
    const auto removed = monitor.feed(make_message(0x133U, {0U, 1U, 2U, 3U}), 10U);
    CO_CHECK(!removed.routed);
    const auto kept = monitor.feed(make_message(0x702U, {5U}), 10U);
    CO_CHECK(kept.routed);
}

void test_sdo_names() {
    CO_CHECK(co::sdo_abort_code_name(0x05030000U) == "toggle bit not alternated");
    CO_CHECK(co::sdo_abort_code_name(0x05040000U) == "SDO protocol timeout");
    CO_CHECK(co::sdo_abort_code_name(0x06010000U) == "unsupported access");
    CO_CHECK(co::sdo_abort_code_name(0x06040041U) == "object not mappable");
    CO_CHECK(co::sdo_abort_code_name(0x06040042U) == "PDO length exceeded");
    CO_CHECK(co::sdo_abort_code_name(0x06090011U) == "subindex does not exist");
    CO_CHECK(co::sdo_abort_code_name(0x060A0023U) == "resource not available");
    CO_CHECK(co::sdo_abort_code_name(0x08000020U) == "data cannot be transferred");
    CO_CHECK(co::sdo_abort_code_name(0x08000022U) == "data cannot be transferred in this state");
    CO_CHECK(co::sdo_abort_code_name(0x00000000U) == "unknown abort");
    CO_CHECK(co::parse_eds_access("ro") == co::EdsAccess::ReadOnly);
    CO_CHECK(co::parse_eds_access("RO") == co::EdsAccess::ReadOnly);
    CO_CHECK(co::parse_eds_access("wo") == co::EdsAccess::WriteOnly);
    CO_CHECK(co::parse_eds_access("WO") == co::EdsAccess::WriteOnly);
    CO_CHECK(co::parse_eds_access("rw") == co::EdsAccess::ReadWrite);
    CO_CHECK(co::parse_eds_access("rwr") == co::EdsAccess::ReadWriteInput);
    CO_CHECK(co::parse_eds_access("RWR") == co::EdsAccess::ReadWriteInput);
    CO_CHECK(co::parse_eds_access("RWW") == co::EdsAccess::ReadWriteOutput);
    CO_CHECK(co::parse_eds_access("const") == co::EdsAccess::Constant);
    CO_CHECK(co::parse_eds_access("CONST") == co::EdsAccess::Constant);
    CO_CHECK(co::parse_eds_access("bogus") == co::EdsAccess::Unknown);
}

void test_sdo_response_frames() {
    const auto abort = co::decode_sdo_frame(
        make_message(0x580U, {0x80U, 0x00U, 0x20U, 0x00U, 0x22U, 0x00U, 0x00U, 0x08U}), true);
    CO_CHECK(abort.has_value() && abort->kind == co::SdoEventKind::Abort);
    if (abort.has_value()) {
        CO_CHECK(abort->abort_code == 0x08000022U);
        CO_CHECK(abort->index == 0x2000U);
    }
    const auto short_abort =
        co::decode_sdo_frame(make_message(0x580U, {0x80U, 0x01U, 0x10U, 0x00U}), true);
    CO_CHECK(short_abort.has_value() && short_abort->abort_code == 0U);
    CO_CHECK(!co::decode_sdo_frame(make_message(0x580U, {0x80U, 0x01U}), true).has_value());
    const auto download =
        co::decode_sdo_frame(make_message(0x580U, {0x60U, 0x00U, 0x20U, 0x00U}), true);
    CO_CHECK(download.has_value() && download->kind == co::SdoEventKind::DownloadResponse);
    const auto expedited = co::decode_sdo_frame(
        make_message(0x580U, {0x43U, 0x00U, 0x20U, 0x00U, 0x11U, 0x22U, 0x33U, 0x44U}), true);
    CO_CHECK(expedited.has_value() && expedited->kind == co::SdoEventKind::UploadResponse);
    if (expedited.has_value()) {
        CO_CHECK(expedited->value == 0x44332211U);
        CO_CHECK(expedited->value_bytes == 4U);
        CO_CHECK(!expedited->segmented);
    }
    const auto shorter = co::decode_sdo_frame(
        make_message(0x580U, {0x47U, 0x00U, 0x20U, 0x00U, 0x11U, 0x22U, 0x33U, 0x00U}), true);
    CO_CHECK(shorter.has_value() && shorter->value_bytes == 3U && shorter->value == 0x332211U);
    const auto segmented =
        co::decode_sdo_frame(make_message(0x580U, {0x41U, 0x00U, 0x20U, 0x00U}), true);
    CO_CHECK(segmented.has_value() && segmented->kind == co::SdoEventKind::UploadResponse &&
             segmented->segmented);
    const auto segment_last =
        co::decode_sdo_frame(make_message(0x580U, {0x00U, 0x00U, 0x20U, 0x00U}), true);
    CO_CHECK(segment_last.has_value() && segment_last->kind == co::SdoEventKind::UploadSegment &&
             segment_last->last);
    const auto segment_more =
        co::decode_sdo_frame(make_message(0x580U, {0x02U, 0x00U, 0x20U, 0x00U}), true);
    CO_CHECK(segment_more.has_value() && segment_more->kind == co::SdoEventKind::UploadSegment &&
             !segment_more->last);
    CO_CHECK(!co::decode_sdo_frame(make_message(0x580U, {0x20U, 0x00U, 0x20U, 0x00U}), true)
                  .has_value());
    CO_CHECK(!co::decode_sdo_frame(make_message(0x580U, {0x40U, 0x00U, 0x20U, 0x00U}), true)
                  .has_value());
}

void test_sdo_request_frames() {
    const auto upload =
        co::decode_sdo_frame(make_message(0x620U, {0x40U, 0x00U, 0x20U, 0x00U}), false);
    CO_CHECK(upload.has_value() && upload->kind == co::SdoEventKind::UploadRequest);
    const auto write =
        co::decode_sdo_frame(make_message(0x620U, {0x23U, 0x00U, 0x20U, 0x00U}), false);
    CO_CHECK(write.has_value() && write->kind == co::SdoEventKind::ExpeditedWriteRequest);
    const auto segmented_write = co::decode_sdo_frame(
        make_message(0x620U, {0x21U, 0x00U, 0x20U, 0x00U, 0x00U, 0x01U, 0x00U, 0x00U}), false);
    CO_CHECK(segmented_write.has_value() &&
             segmented_write->kind == co::SdoEventKind::SegmentedDownloadRequest);
    const auto too_large = co::decode_sdo_frame(
        make_message(0x620U, {0x21U, 0x00U, 0x20U, 0x00U, 0x00U, 0x20U, 0x00U, 0x00U}), false);
    CO_CHECK(too_large.has_value() && too_large->kind == co::SdoEventKind::TooLarge);
    const auto short_segment =
        co::decode_sdo_frame(make_message(0x620U, {0x21U, 0x00U, 0x20U, 0x00U}), false);
    CO_CHECK(short_segment.has_value() &&
             short_segment->kind == co::SdoEventKind::SegmentedDownloadRequest);
    const auto request_segment =
        co::decode_sdo_frame(make_message(0x620U, {0x00U, 0x00U, 0x20U, 0x00U}), false);
    CO_CHECK(request_segment.has_value() &&
             request_segment->kind == co::SdoEventKind::DownloadSegment && request_segment->last);
    CO_CHECK(!co::decode_sdo_frame(make_message(0x620U, {0x60U, 0x00U, 0x20U, 0x00U}), false)
                  .has_value());
}

void test_sdo_event_json() {
    const auto expedited = co::decode_sdo_frame(
        make_message(0x580U, {0x43U, 0x00U, 0x20U, 0x00U, 0x11U, 0x22U, 0x33U, 0x44U}), true);
    CO_CHECK(expedited.has_value());
    if (!expedited.has_value()) {
        return;
    }
    const nlohmann::json encoded = *expedited;
    CO_CHECK(encoded["kind"] == "UploadResponse");
    co::SdoEvent decoded{};
    co::from_json(encoded, decoded);
    CO_CHECK(decoded.kind == expedited->kind && decoded.value == expedited->value);
    co::SdoEvent untouched = *expedited;
    co::from_json(nlohmann::json{123}, untouched);
    CO_CHECK(untouched.kind == expedited->kind);
    CO_CHECK(!expedited->to_string().empty());
}

void test_monitor() {
    static_assert(sizeof(co::Monitor) > 100'000U, "Monitor must be heap-allocated");
    const auto dictionary = make_dictionary();
    CO_CHECK(dictionary != nullptr);
    if (dictionary == nullptr) {
        return;
    }

    std::array<co::CobIdBinding, 2> bindings{};
    bindings[0].slot = 0U;
    bindings[0].channel_id = 1U;
    bindings[0].node_id = 2U;
    bindings[0].dictionary = dictionary.get();
    bindings[1].slot = 1U;
    bindings[1].channel_id = 1U;
    bindings[1].node_id = 3U;
    bindings[1].dictionary = dictionary.get();

    auto monitor = std::make_unique<co::Monitor>();
    monitor->rebuild(std::span<const co::CobIdBinding>{bindings.data(), bindings.size()});
    const std::string monitor_text = monitor->to_string();
    // @scenario canopen/core#Monitor diagnostics
    CO_CHECK(monitor_text.find("bindings=2") != std::string::npos);
    CO_CHECK(monitor_text.find("routes=") != std::string::npos);
    CO_CHECK(monitor_text.find("epoch=") != std::string::npos);
    monitor_check_decoding(*monitor);
    monitor_check_remap(*monitor);
    monitor_check_expiry(*monitor);
    monitor_check_rebuild(*monitor, std::span<const co::CobIdBinding>{bindings.data(), 1U});
}

void test_core_surface() {
    const std::string cmake = read_repo_file("src/canopen/CMakeLists.txt");
    // @scenario canopen/core#Core links without transport
    CO_CHECK(cmake.find("target_link_libraries(nexigen_canopen PUBLIC nexigen_core "
                        "nexigen_wire)") != std::string::npos);
    // @scenario wire/can-vocabulary#Canopen no longer depends on hw
    CO_CHECK(cmake.find("nexigen_hw") == std::string::npos);
    CO_CHECK(cmake.find("nexigen_com") == std::string::npos);
    CO_CHECK(cmake.find("nexigen_app") == std::string::npos);
    CO_CHECK(cmake.find("imgui") == std::string::npos);
    CO_CHECK(cmake.find("glfw") == std::string::npos);

    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    bool clean = true;
    const auto inspect = [&clean](const std::filesystem::directory_entry& entry) {
        if (!entry.is_regular_file()) {
            return;
        }
        const auto extension = entry.path().extension();
        if (extension != ".hpp" && extension != ".cpp") {
            return;
        }
        std::ifstream input(entry.path(), std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(input)),
                               std::istreambuf_iterator<char>());
        for (const char* forbidden :
             {"nexigen/com/", "nexigen/app/", "nexigen/hw/", "imgui", "glfw", "tools/"}) {
            clean = clean && text.find(forbidden) == std::string::npos;
        }
    };
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(root / "include/nexigen/canopen")) {
        inspect(entry);
    }
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root / "src/canopen")) {
        inspect(entry);
    }
    CO_CHECK(clean);
}

void test_monitor_throughput() {
    const auto dictionary = make_dictionary();
    CO_CHECK(dictionary != nullptr);
    if (dictionary == nullptr) {
        return;
    }
    std::array<co::CobIdBinding, 1> bindings{};
    bindings[0].slot = 0U;
    bindings[0].channel_id = 1U;
    bindings[0].node_id = 2U;
    bindings[0].dictionary = dictionary.get();
    auto monitor = std::make_unique<co::Monitor>();
    monitor->rebuild(std::span<const co::CobIdBinding>{bindings.data(), bindings.size()});

    const auto frame = make_message(0x302U, {0U, 1U, 2U, 3U});
    constexpr std::uint64_t iterations = 200'000U;
    const auto started = std::chrono::steady_clock::now();
    std::uint64_t routed = 0U;
    for (std::uint64_t index = 0U; index < iterations; ++index) {
        if (monitor->feed(frame, index).routed) {
            ++routed;
        }
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now() - started);
    CO_CHECK(routed == iterations);
    CO_CHECK(elapsed < std::chrono::seconds(2));
    std::printf("monitor throughput: %llu frames in %lld ns\n",
                static_cast<unsigned long long>(iterations),
                static_cast<long long>(elapsed.count()));
}

} // namespace

int main() {
    test_vocabulary();
    test_eds_parser();
    test_eds_parser_edges();
    test_eds_parser_values();
    test_eds_parser_load_errors();
    test_eds_parser_misc();
    test_pdo_unpack();
    test_sdo_assembler();
    test_sdo_assembler_edges();
    test_cob_id_router();
    test_protocol_decoders();
    test_sdo_names();
    test_sdo_response_frames();
    test_sdo_request_frames();
    test_sdo_event_json();
    test_pdo_config();
    test_monitor();
    test_monitor_throughput();
    test_core_surface();
    std::printf("canopen core tests: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
