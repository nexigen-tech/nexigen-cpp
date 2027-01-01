// nexigen-export MCAP adapter edge paths (change raise-aggregate-coverage,
// task 2.2): create/verify error returns, moved-from guards, schema and channel
// defaulting, opaque writes and a post-error latch.
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <unistd.h>
#include <utility>

#include "mcap_output.hpp"

namespace {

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

[[nodiscard]] std::string unique_dir(std::string_view tag) {
    static int counter = 0;
    ++counter;
    const std::string path = "/tmp/opencode/nexigen_mcap_" + std::string(tag) + "_" +
                             std::to_string(static_cast<long long>(::getpid())) + "_" +
                             std::to_string(counter);
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
    static_cast<void>(std::filesystem::create_directories(path, error));
    return path;
}

[[nodiscard]] std::string read_file(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
}

void remove_tree(const std::string& path) {
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
}

void test_create_and_verify() {
    const std::string dir = unique_dir("roundtrip");
    const std::string path = dir + "/session.mcap";
    auto writer = nexigen::exportc::McapOutput::create(path);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        remove_tree(dir);
        return;
    }

    const auto default_channel = writer->add_channel("topic/default", "", "", "", "");
    NX_CHECK(default_channel.has_value());
    const auto explicit_channel = writer->add_channel(
        "topic/explicit", "nexigen.test.Payload", "protobuf", R"({"type":"object"})", "protobuf");
    NX_CHECK(explicit_channel.has_value());

    NX_CHECK(writer->write(*default_channel, 1U, 10U, 11U, R"({"value":1})"));
    const std::array<std::byte, 4> bytes{std::byte{0x01}, std::byte{0x02}, std::byte{0x03},
                                         std::byte{0x04}};
    NX_CHECK(writer->write_bytes(*explicit_channel, 2U, 20U, 21U, bytes));

    NX_CHECK(writer->close());
    const auto verified = nexigen::exportc::McapOutput::verify(path);
    NX_CHECK(verified.has_value());
    if (verified.has_value()) {
        NX_CHECK(*verified == 2U);
    }
    remove_tree(dir);
}

void test_moved_from_guards() {
    const std::string dir = unique_dir("moved");
    auto writer = nexigen::exportc::McapOutput::create(dir + "/session.mcap");
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        remove_tree(dir);
        return;
    }
    nexigen::exportc::McapOutput moved = std::move(*writer);
    (void)moved.close();

    NX_CHECK(!writer->add_channel("topic", "", "", "", "").has_value());
    NX_CHECK(!writer->write(0U, 0U, 0U, 0U, "x"));
    NX_CHECK(!writer->write_bytes(0U, 0U, 0U, 0U, std::span<const std::byte>{}));
    NX_CHECK(!writer->close());
    remove_tree(dir);
}

void test_create_failure() {
    const auto writer =
        nexigen::exportc::McapOutput::create("/tmp/opencode/definitely/missing/dir/s.mcap");
    NX_CHECK(!writer.has_value());
    if (!writer.has_value()) {
        NX_CHECK(writer.error() == nexigen::core::ErrorCode::SystemError);
    }
}

void test_verify_failures() {
    const std::string dir = unique_dir("verify");
    const auto missing = nexigen::exportc::McapOutput::verify(dir + "/absent.mcap");
    NX_CHECK(!missing.has_value());
    if (!missing.has_value()) {
        NX_CHECK(missing.error() == nexigen::core::ErrorCode::CorruptData);
    }

    const std::string garbage = dir + "/garbage.mcap";
    {
        std::ofstream output(garbage, std::ios::binary);
        output << "not an mcap";
    }
    NX_CHECK(!nexigen::exportc::McapOutput::verify(garbage).has_value());

    // A valid footer with no channels is rejected as corrupt.
    const std::string empty = dir + "/empty.mcap";
    auto writer = nexigen::exportc::McapOutput::create(empty);
    NX_CHECK(writer.has_value());
    if (writer.has_value()) {
        NX_CHECK(writer->close());
        NX_CHECK(!nexigen::exportc::McapOutput::verify(empty).has_value());
    }
    remove_tree(dir);
}

void test_write_error_latches() {
    const std::string dir = unique_dir("latch");
    auto writer = nexigen::exportc::McapOutput::create(dir + "/session.mcap");
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        remove_tree(dir);
        return;
    }
    const auto channel = writer->add_channel("topic", "", "", "", "");
    NX_CHECK(channel.has_value());
    // An unregistered channel makes the MCAP writer reject the message.
    NX_CHECK(!writer->write(static_cast<std::uint16_t>(*channel + 1000U), 0U, 0U, 0U, "x"));
    // The failure latch turns every later operation into a no-op false.
    NX_CHECK(!writer->add_channel("topic/next", "", "", "", "").has_value());
    NX_CHECK(!writer->write(*channel, 0U, 0U, 0U, "x"));
    NX_CHECK(!writer->close());
    remove_tree(dir);
}

void test_move_assignment() {
    const std::string dir = unique_dir("assign");
    auto first = nexigen::exportc::McapOutput::create(dir + "/first.mcap");
    auto second = nexigen::exportc::McapOutput::create(dir + "/second.mcap");
    NX_CHECK(first.has_value() && second.has_value());
    if (first.has_value() && second.has_value()) {
        *first = std::move(*second);
        const auto channel = first->add_channel("moved/topic", "", "", "", "");
        NX_CHECK(channel.has_value());
        NX_CHECK(first->write(channel.value_or(0U), 1U, 10U, 11U, R"({"moved":1})"));
        NX_CHECK(first->close());
        NX_CHECK(nexigen::exportc::McapOutput::verify(dir + "/second.mcap").has_value());
    }
    remove_tree(dir);
}

void test_opaque_encoding_preserved() {
    const std::string dir = unique_dir("opaque");
    const std::string path = dir + "/opaque.mcap";
    auto writer = nexigen::exportc::McapOutput::create(path);
    NX_CHECK(writer.has_value());
    if (!writer.has_value()) {
        remove_tree(dir);
        return;
    }
    const auto channel = writer->add_channel("topic/opaque", "test.Opaque", "protobuf",
                                             R"({"type":"object"})", "protobuf");
    NX_CHECK(channel.has_value());
    const std::array<std::byte, 4> payload{std::byte{0x01}, std::byte{0x02}, std::byte{0x03},
                                           std::byte{0x04}};
    if (channel.has_value()) {
        NX_CHECK(writer->write_bytes(*channel, 7U, 100U, 100U, payload));
    }
    NX_CHECK(writer->close());
    const std::string bytes = read_file(path);
    // @scenario recorder/export#Opaque encoding is preserved
    NX_CHECK(bytes.find("test.Opaque") != std::string::npos);
    NX_CHECK(bytes.find("protobuf") != std::string::npos);
    NX_CHECK(bytes.find(R"({"type":"object"})") != std::string::npos);
    const std::string raw(reinterpret_cast<const char*>(payload.data()), payload.size());
    NX_CHECK(bytes.find(raw) != std::string::npos);
    remove_tree(dir);
}

} // namespace

int main() {
    test_create_and_verify();
    test_opaque_encoding_preserved();
    test_moved_from_guards();
    test_move_assignment();
    test_create_failure();
    test_verify_failures();
    test_write_error_latches();
    std::printf("mcap_output: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
