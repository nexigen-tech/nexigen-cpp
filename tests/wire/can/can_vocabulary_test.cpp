// Wire CAN vocabulary contracts: helpers, JSON and formatter coverage.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/wire/can/can_channel_state.hpp>
#include <nexigen/wire/can/can_channel_status.hpp>
#include <nexigen/wire/can/can_error_flags.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_frame_flags.hpp>
#include <nexigen/wire/can/can_message.hpp>
#include <nexigen/wire/can/can_message_batch.hpp>
#include <nexigen/wire/can/can_message_kind.hpp>
#include <nexigen/wire/can/can_message_origin.hpp>
#include <nexigen/wire/can/can_timestamp_source.hpp>

namespace wire = nexigen::wire::can;

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const char* text) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n", text);
    }
}

std::string read_text(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

std::filesystem::path repo_root() {
    return std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path();
}

// @scenario wire/can-vocabulary#The wire module depends only on core
void test_wire_target_links_only_core() {
    const auto root = repo_root();
    const std::string can_cmake = read_text(root / "src/wire/can/CMakeLists.txt");
    const std::string schema_cmake = read_text(root / "src/wire/schema/CMakeLists.txt");
    check(can_cmake.find("target_link_libraries(nexigen_wire PUBLIC nexigen_core)") !=
              std::string::npos,
          "nexigen_wire links nexigen_core");
    check(can_cmake.find("nexigen_") != std::string::npos, "wire target declared");
    check(schema_cmake.find("target_link_libraries") == std::string::npos,
          "schema file adds no extra links");
    check(can_cmake.find("nexigen_com") == std::string::npos, "wire does not link com");
    check(can_cmake.find("nexigen_hw") == std::string::npos, "wire does not link hw");
}

void test_wire_consumers_rank_above_wire() {
    const auto root = repo_root();
    const std::string layering = read_text(root / "cmake/layering.tsv");
    auto rank_of = [&layering](const std::string& module) -> int {
        std::istringstream lines(layering);
        std::string line;
        while (std::getline(lines, line)) {
            if (line.empty() || line[0] == '#') {
                continue;
            }
            std::istringstream cells(line);
            std::string name;
            int rank = -1;
            if (std::getline(cells, name, '\t') && cells >> rank && name == module) {
                return rank;
            }
        }
        return -1;
    };
    check(rank_of("wire") == 1, "wire rank is 1");
    check(rank_of("canopen") == 4, "canopen rank is 4");
    check(rank_of("hw") > 1, "hw ranks above wire");
    check(rank_of("synchro") > 1, "synchro ranks above wire");
    const std::set<std::string> expected_consumers{"canopen", "hw", "synchro"};
    const std::filesystem::path include_root = root / "include" / "nexigen";
    for (const auto& entry : std::filesystem::recursive_directory_iterator(include_root)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".hpp") {
            continue;
        }
        const std::string text = read_text(entry.path());
        if (text.find("#include <nexigen/wire/can/") == std::string::npos) {
            continue;
        }
        const std::filesystem::path relative =
            std::filesystem::relative(entry.path(), include_root);
        const std::string module = (*relative.begin()).string();
        if (module == "wire") {
            continue;
        }
        check(expected_consumers.count(module) != 0U, "wire/can consumer is expected module");
        check(rank_of(module) > 1, "wire/can consumer ranks above wire");
    }
}

void test_wire_header_inventory() {
    const auto root = repo_root();
    const std::filesystem::path dir = root / "include" / "nexigen" / "wire" / "can";
    std::set<std::string> actual;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".hpp") {
            actual.insert(entry.path().filename().string());
        }
    }
    const std::set<std::string> expected{
        "can_channel_state.hpp", "can_channel_status.hpp", "can_error_flags.hpp",
        "can_frame_flags.hpp",   "can_message.hpp",        "can_message_batch.hpp",
        "can_message_kind.hpp",  "can_message_origin.hpp", "can_timestamp_source.hpp"};
    // @scenario wire/can-vocabulary#Wire carries the ten CAN vocabulary headers
    check(actual == expected, "wire/can carries the nine vocabulary headers");
    const std::string message = read_text(dir / "can_message.hpp");
    check(message.find("event_rx") != std::string::npos &&
              message.find("event_status") != std::string::npos,
          "event codes live in can_message.hpp");
}

// @scenario wire/can-vocabulary#Compiled units are under wire
void test_compiled_units_are_under_wire() {
    const auto root = repo_root();
    const std::filesystem::path dir = root / "src/wire/can";
    for (const char* unit :
         {"can_message.cpp", "can_message_batch.cpp", "can_error_flags.cpp", "can_frame_flags.cpp",
          "can_channel_status.cpp", "vocabulary_json.cpp"}) {
        check(std::filesystem::is_regular_file(dir / unit), unit);
    }
}

} // namespace

int run_can_wire_vocabulary_test() {
    test_wire_target_links_only_core();
    test_wire_consumers_rank_above_wire();
    test_wire_header_inventory();
    test_compiled_units_are_under_wire();
    // Enum helpers: to_string/from_string/to_json/from_json/std::formatter.
    // @scenario wire/can-vocabulary#Enum helpers resolve in the new namespace
    wire::CanMessageKind kind = wire::CanMessageKind::FdData;
    check(wire::to_string(kind) == "FdData", "kind to_string");
    check(wire::from_string("Remote", kind) && kind == wire::CanMessageKind::Remote,
          "kind from_string");
    check(!wire::from_string("NoSuchKind", kind) && kind == wire::CanMessageKind::Remote,
          "kind from_string miss keeps value");
    nlohmann::json kind_json;
    wire::to_json(kind_json, kind);
    check(kind_json == "Remote", "kind to_json");
    wire::CanMessageKind kind_parsed = wire::CanMessageKind::ClassicData;
    wire::from_json(kind_json, kind_parsed);
    check(kind_parsed == kind, "kind from_json");
    check(std::format("{}", kind) == "Remote", "kind formatter");

    wire::CanMessageOrigin origin = wire::CanMessageOrigin::LocalTransmit;
    check(wire::to_string(origin) == "LocalTransmit", "origin to_string");
    check(wire::from_string("ExternalDevice", origin) &&
              origin == wire::CanMessageOrigin::ExternalDevice,
          "origin from_string");
    nlohmann::json origin_json;
    wire::to_json(origin_json, origin);
    wire::CanMessageOrigin origin_parsed = wire::CanMessageOrigin::Unknown;
    wire::from_json(origin_json, origin_parsed);
    check(origin_parsed == origin, "origin json round-trip");
    check(std::format("{}", origin) == "ExternalDevice", "origin formatter");

    wire::CanTimestampSource source = wire::CanTimestampSource::Hardware;
    check(wire::to_string(source) == "Hardware", "source to_string");
    check(wire::from_string("Simulated", source) && source == wire::CanTimestampSource::Simulated,
          "source from_string");
    nlohmann::json source_json;
    wire::to_json(source_json, source);
    wire::CanTimestampSource source_parsed = wire::CanTimestampSource::Hardware;
    wire::from_json(source_json, source_parsed);
    check(source_parsed == source, "source json round-trip");
    check(std::format("{}", source) == "Simulated", "source formatter");

    wire::CanChannelState state = wire::CanChannelState::BusOff;
    check(wire::to_string(state) == "BusOff", "state to_string");
    check(wire::from_string("ErrorPassive", state) && state == wire::CanChannelState::ErrorPassive,
          "state from_string");
    nlohmann::json state_json;
    wire::to_json(state_json, state);
    wire::CanChannelState state_parsed = wire::CanChannelState::Unknown;
    wire::from_json(state_json, state_parsed);
    check(state_parsed == state, "state json round-trip");
    check(std::format("{}", state) == "ErrorPassive", "state formatter");

    wire::CanErrorFlags error_flags{};
    error_flags.bits = wire::CanErrorFlags::bit_error | wire::CanErrorFlags::crc_error;
    check(error_flags.to_string() == "bit_error,crc_error", "error flags to_string");
    check(wire::to_string(error_flags) == "bit_error,crc_error", "error flags free to_string");
    nlohmann::json error_json;
    wire::to_json(error_json, error_flags);
    check(error_json == error_flags.bits, "error flags to_json");
    wire::CanErrorFlags error_parsed{};
    wire::from_json(error_json, error_parsed);
    check(error_parsed.bits == error_flags.bits, "error flags from_json");
    check(std::format("{}", error_flags) == "bit_error,crc_error", "error flags formatter");

    wire::CanFrameFlags frame_flags{};
    frame_flags.bits =
        wire::CanFrameFlags::bit_rate_switch | wire::CanFrameFlags::has_hardware_timestamp;
    check(frame_flags.to_string() == "brs,hardware_timestamp", "frame flags to_string");
    check(wire::to_string(frame_flags) == "brs,hardware_timestamp", "frame flags free to_string");
    nlohmann::json frame_json;
    wire::to_json(frame_json, frame_flags);
    check(frame_json == frame_flags.bits, "frame flags to_json");
    wire::CanFrameFlags frame_parsed{};
    wire::from_json(frame_json, frame_parsed);
    check(frame_parsed.bits == frame_flags.bits, "frame flags from_json");
    check(std::format("{}", frame_flags) == "brs,hardware_timestamp", "frame flags formatter");

    // Struct helpers: to_string, std::formatter, JSON pair (throwing disabled).
    // @scenario wire/can-vocabulary#Struct JSON and formatter still work
    wire::CanMessage message{};
    message.kind = wire::CanMessageKind::ClassicData;
    message.channel_id = 2U;
    message.can_id = 0x123U;
    message.dlc = 1U;
    message.data[0] = 0x5AU;
    const std::string message_text = message.to_string();
    check(message_text.find("CanMessage(") == 0U &&
              message_text.find("id=0x123") != std::string::npos,
          "message to_string");
    check(wire::to_string(message) == message_text, "message free to_string");
    check(std::format("{}", message) == message_text, "message formatter");
    nlohmann::json message_json;
    wire::to_json(message_json, message);
    wire::CanMessage message_parsed{};
    wire::from_json(message_json, message_parsed);
    check(message_parsed.can_id == 0x123U && message_parsed.channel_id == 2U &&
              message_parsed.data[0] == 0x5AU,
          "message json round-trip");
    wire::from_json(nlohmann::json::array(), message_parsed);
    check(message_parsed.can_id == 0x123U, "message from_json non-object is a no-op");

    wire::CanMessageBatch batch{};
    batch.channel_id = 2U;
    batch.count = 1U;
    batch.messages[0].channel_id = 2U;
    batch.messages[0].can_id = 0x123U;
    const std::string batch_text = batch.to_string();
    check(batch_text.find("CanMessageBatch(") == 0U, "batch to_string");
    check(wire::to_string(batch) == batch_text, "batch free to_string");
    check(std::format("{}", batch) == batch_text, "batch formatter");
    nlohmann::json batch_json;
    wire::to_json(batch_json, batch);
    wire::CanMessageBatch batch_parsed{};
    wire::from_json(batch_json, batch_parsed);
    check(batch_parsed.count == 1U && batch_parsed.messages[0].can_id == 0x123U,
          "batch json round-trip");
    wire::from_json(nlohmann::json::array(), batch_parsed);
    check(batch_parsed.count == 1U, "batch from_json non-object is a no-op");

    wire::CanChannelStatus status{};
    status.state = wire::CanChannelState::Warning;
    status.rx_count = 7U;
    const std::string status_text = status.to_string();
    check(status_text.find("CanChannelStatus(") == 0U, "status to_string");
    check(wire::to_string(status) == status_text, "status free to_string");
    check(std::format("{}", status) == status_text, "status formatter");
    nlohmann::json status_json;
    wire::to_json(status_json, status);
    wire::CanChannelStatus status_parsed{};
    wire::from_json(status_json, status_parsed);
    check(status_parsed.state == wire::CanChannelState::Warning && status_parsed.rx_count == 7U,
          "status json round-trip");
    wire::from_json(nlohmann::json::array(), status_parsed);
    check(status_parsed.rx_count == 7U, "status from_json non-object is a no-op");

    // Six event-code constants.
    check(wire::event_rx == 0x2100U, "event_rx code");
    check(wire::event_tx == 0x2101U, "event_tx code");
    check(wire::event_error == 0x2102U, "event_error code");
    check(wire::event_overload == 0x2103U, "event_overload code");
    check(wire::event_bus_idle == 0x2104U, "event_bus_idle code");
    check(wire::event_status == 0x2105U, "event_status code");
    std::printf("wire can vocabulary: %d checks, %d failures\n", checks, failures);
    return failures;
}
