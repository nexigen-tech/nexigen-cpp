// @scenario canopen/decoders#Fixture frames decode identically
// @scenario canopen/decoders#Text and JSON rendering is unchanged
// Decode golden (change canopen-decoders, task 1.2).
//
// Pins the decoded values and their text/JSON forms for the fixture frames and
// the fixture EDS file. Run with NEXIGEN_UPDATE_DECODE_GOLDEN=1 to rewrite the
// file; the normal run compares against it.
#include <array>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <fstream>
#include <initializer_list>
#include <memory>
#include <span>
#include <sstream>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/eds_parser.hpp>
#include <nexigen/canopen/eds_dictionary.hpp>
#include <nexigen/canopen/monitor_frame_result.hpp>
#include <nexigen/wire/can/can_message.hpp>

#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/co_decoded.hpp>
#include <nexigen/canopen/decode/eds_library.hpp>
#include <nexigen/canopen/decode/canopen_decoder.hpp>
#include <nexigen/canopen/decode/router_bindings.hpp>

#include "decode_fixtures.hpp"

#ifndef NEXIGEN_DECODE_FIXTURE_DIR
#error "NEXIGEN_DECODE_FIXTURE_DIR must point at tests/canopen/fixtures"
#endif
#ifndef NEXIGEN_DECODE_GOLDEN_FILE
#error "NEXIGEN_DECODE_GOLDEN_FILE must point at the golden file"
#endif

namespace {

namespace cod = nexigen::canopen::decode;
namespace codt = nexigen::canopen::decode::test;
namespace co = nexigen::canopen;
namespace hwcan = nexigen::wire::can;

std::string fixture_path(const char* name) {
    return std::string{NEXIGEN_DECODE_FIXTURE_DIR} + "/" + name;
}

std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

/// @brief Keep one rendered value on one golden line.
std::string one_line(std::string value) {
    std::string out;
    out.reserve(value.size());
    for (const char ch : value) {
        if (ch == '\n') {
            out += "\\n";
        } else if (ch == '\r') {
            out += "\\r";
        } else if (ch == '\t') {
            out += "\\t";
        } else {
            out += ch;
        }
    }
    return out;
}

std::string render_decoded(const cod::CoDecoded& decoded) {
    std::string out;
    out += std::format("to_string={}\n", one_line(decoded.to_string()));
    out += std::format("format={}\n", one_line(std::format("{}", decoded)));
    out += std::format("json={}\n", one_line(nlohmann::json(decoded).dump()));
    out += std::format("inspector={}\n", one_line(cod::co_inspector_text(decoded)));
    for (std::size_t index = 0U; index < decoded.signal_count; ++index) {
        out += std::format("signal.{}={}\n", index, one_line(decoded.signals[index].to_string()));
    }
    return out;
}

std::string eds_section(const std::string& eds_path, const std::string& eds_text,
                        const cod::EdsDictionary* dictionary) {
    std::string out = "[eds]\n";
    cod::EdsLibrary library;
    const cod::EdsLoadResult loaded = library.load(eds_path);
    out += std::format("library={}\n", one_line(loaded.to_string()));
    out += std::format("library_find={}\n", library.find(eds_path) != nullptr);
    out += std::format("library_files={}\n", library.file_count());
    auto parsed = co::EdsParser::parse(eds_text, "decode.eds");
    out += std::format("parse={}\n", one_line(parsed.to_string()));
    if (dictionary != nullptr) {
        out += std::format("dictionary={}\n", one_line(dictionary->to_string()));
        out += std::format("objects={}\n", dictionary->object_count());
        for (const co::EdsObject& object : dictionary->objects()) {
            out += std::format("object={}\n", one_line(object.to_string()));
        }
        for (const co::EdsPdoMapping& mapping : dictionary->mappings()) {
            out += std::format("mapping.count={}\n", mapping.count);
            for (std::size_t index = 0U; index < mapping.count; ++index) {
                out += std::format("mapping.{}={:04x}/{}:{} bits\n", index,
                                   mapping.entries[index].index, mapping.entries[index].subindex,
                                   mapping.entries[index].bits);
            }
        }
        for (const co::EdsCobIdEntry& entry : dictionary->cob_ids()) {
            out +=
                std::format("cob_id.comm={:04x} transmit={} disabled={} value={}\n",
                            entry.comm_index, entry.transmit, entry.disabled, entry.cob_id.value);
        }
    }
    return out;
}

std::string registry_section(const codt::Fixture& fixture) {
    std::string out = "[registry]\n";
    const cod::NodeBinding* binding = fixture.registry.find(1U, 2U);
    if (binding != nullptr) {
        out += std::format("binding={}\n", one_line(binding->to_string()));
        out += std::format("binding_json={}\n", one_line(nlohmann::json(*binding).dump()));
    }
    out += std::format("registry={}\n", one_line(fixture.registry.to_string()));
    std::array<co::CobIdBinding, cod::CanOpenRegistry::capacity> bindings{};
    const std::size_t count = cod::collect_bindings(
        fixture.registry, std::span<co::CobIdBinding>{bindings.data(), bindings.size()});
    out += std::format("collected={}\n", count);
    co::CobIdRouter router{};
    cod::rebuild_router(router, fixture.registry);
    out += std::format("router={}\n", one_line(router.to_string()));
    return out;
}

std::string decode_case(const std::shared_ptr<const cod::EdsDictionary>& dictionary,
                        std::string_view name, const hwcan::CanMessage& message,
                        std::uint64_t now_ns, std::uint8_t map_epoch = 0U) {
    codt::Fixture fixture{dictionary};
    cod::CanOpenDecoder decoder{fixture.registry};
    const cod::CoDecoded decoded = decoder.decode(message, map_epoch, now_ns);
    return std::format("[frame.{}]\n{}", name, render_decoded(decoded));
}

std::string sdo_write_case(const std::shared_ptr<const cod::EdsDictionary>& dictionary) {
    codt::Fixture fixture{dictionary};
    cod::CanOpenDecoder decoder{fixture.registry};
    const auto request =
        codt::make_message(0x602U, {0x2FU, 0x00U, 0x20U, 0x00U, 0x2AU, 0U, 0U, 0U});
    static_cast<void>(decoder.decode(request, 0U, 0U));
    const auto response = codt::make_message(0x582U, {0x60U, 0x00U, 0x20U, 0x00U, 0U, 0U, 0U, 0U});
    const cod::CoDecoded decoded = decoder.decode(response, 0U, 1U);
    return std::format("[frame.sdo_write]\n{}", render_decoded(decoded));
}

std::string sdo_abort_case(const std::shared_ptr<const cod::EdsDictionary>& dictionary) {
    codt::Fixture fixture{dictionary};
    cod::CanOpenDecoder decoder{fixture.registry};
    const auto request =
        codt::make_message(0x602U, {0x2FU, 0x00U, 0x20U, 0x00U, 0x2AU, 0U, 0U, 0U});
    static_cast<void>(decoder.decode(request, 0U, 0U));
    const auto abort =
        codt::make_message(0x582U, {0x80U, 0x00U, 0x20U, 0x00U, 0x00U, 0x00U, 0x02U, 0x06U});
    const cod::CoDecoded decoded = decoder.decode(abort, 1U, 2U);
    return std::format("[frame.sdo_abort]\n{}", render_decoded(decoded));
}

std::string
present_completed_write_case(const std::shared_ptr<const cod::EdsDictionary>& dictionary) {
    codt::Fixture fixture{dictionary};
    cod::CanOpenDecoder decoder{fixture.registry};
    const auto request =
        codt::make_message(0x602U, {0x2FU, 0x00U, 0x20U, 0x00U, 0x2AU, 0U, 0U, 0U});
    static_cast<void>(decoder.feed_frame(request, 0U));
    const auto response = codt::make_message(0x582U, {0x60U, 0x00U, 0x20U, 0x00U, 0U, 0U, 0U, 0U});
    const co::MonitorFrameResult result = decoder.feed_frame(response, 1U);

    cod::CanOpenDecoder::CompletedWrite write{};
    const cod::CanOpenDecoder::CompletedWrite* write_ptr = nullptr;
    if (result.completed_write.has_value()) {
        write.index = result.completed_write->index;
        write.subindex = result.completed_write->subindex;
        write.size = static_cast<std::uint16_t>(result.completed_write->size);
        write_ptr = &write;
    }
    const cod::CoDecoded decoded = decoder.present(response, 0U, write_ptr);
    return std::format("[frame.present_completed_write]\n{}", render_decoded(decoded));
}

std::string direct_pdo_case(const std::shared_ptr<const cod::EdsDictionary>& dictionary) {
    cod::EdsPdoMapping mapping{};
    mapping.count = 1U;
    mapping.entries[0] = {0x2002U, 0U, 32U};
    const auto message = codt::make_message(0x302U, {0x00U, 0x00U, 0xC0U, 0x3FU});
    cod::CoDecoded decoded{};
    static_cast<void>(cod::decode_pdo(message, mapping, dictionary.get(), decoded));
    return std::format("[frame.pdo_direct_real]\n{}", render_decoded(decoded));
}

std::string build_golden() {
    const std::string eds_path = fixture_path("decode.eds");
    const std::string eds_text = read_file(eds_path);
    auto parsed = co::EdsParser::parse(eds_text, "decode.eds");
    std::shared_ptr<const cod::EdsDictionary> dictionary{};
    if (parsed.ok()) {
        dictionary = std::shared_ptr<const cod::EdsDictionary>(std::move(parsed.dictionary));
    }

    std::string out =
        "# CANopen decode golden (change canopen-decoders).\n"
        "# Generated by the decode golden test; run with NEXIGEN_UPDATE_DECODE_GOLDEN=1.\n";
    out += eds_section(eds_path, eds_text, dictionary.get());
    if (dictionary == nullptr) {
        out += "[error]\nparse_failed=true\n";
        return out;
    }

    {
        codt::Fixture fixture{dictionary};
        out += registry_section(fixture);
    }
    out += decode_case(dictionary, "nmt_start", codt::make_message(0x000U, {1U, 0U}), 1'000U);
    out +=
        decode_case(dictionary, "heartbeat_operational", codt::make_message(0x702U, {5U}), 2'000U);
    out +=
        decode_case(dictionary, "emcy",
                    codt::make_message(0x082U, {0x00U, 0x10U, 0x01U, 0U, 0U, 0U, 0U, 0U}), 3'000U);
    out += decode_case(dictionary, "sync", codt::make_message(0x080U, {0U}), 4'000U);
    out += decode_case(
        dictionary, "sdo_upload",
        codt::make_message(0x582U, {0x43U, 0x00U, 0x10U, 0x00U, 0x78U, 0x56U, 0x34U, 0x12U}),
        5'000U);
    out += sdo_write_case(dictionary);
    out += sdo_abort_case(dictionary);
    out += decode_case(
        dictionary, "tpdo_default",
        codt::make_message(0x302U, {0x78U, 0x56U, 0x34U, 0x12U, 0xFEU, 0xFFU, 0x00U, 0x00U}),
        6'000U);
    out += direct_pdo_case(dictionary);
    out += present_completed_write_case(dictionary);
    return out;
}

} // namespace

namespace nexigen::canopen::decode::test {

int run_decode_golden_tests() {
    const std::string expected = read_file(NEXIGEN_DECODE_GOLDEN_FILE);
    const std::string actual = build_golden();
    const bool update = std::getenv("NEXIGEN_UPDATE_DECODE_GOLDEN") != nullptr;
    if (update) {
        std::ofstream out(NEXIGEN_DECODE_GOLDEN_FILE, std::ios::binary | std::ios::trunc);
        out << actual;
        out.close();
        std::printf("decode golden: wrote %s\n", NEXIGEN_DECODE_GOLDEN_FILE);
        return 0;
    }
    // @scenario canopen/core#Viewer compatibility
    if (expected != actual) {
        std::fprintf(stderr, "decode golden mismatch at %s\n", NEXIGEN_DECODE_GOLDEN_FILE);
        std::size_t line = 1U;
        std::size_t offset = 0U;
        while (offset < expected.size() && offset < actual.size() &&
               expected[offset] == actual[offset]) {
            if (expected[offset] == '\n') {
                ++line;
            }
            ++offset;
        }
        std::fprintf(stderr, "  first difference at line %zu\n", line);
        const std::size_t begin = offset > 80U ? offset - 80U : 0U;
        std::fprintf(stderr, "  expected: %.160s\n", expected.c_str() + begin);
        std::fprintf(stderr, "  actual:   %.160s\n", actual.c_str() + begin);
        return 1;
    }
    std::printf("decode golden: ok\n");
    return 0;
}

} // namespace nexigen::canopen::decode::test
