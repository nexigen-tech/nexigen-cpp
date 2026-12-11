// libFuzzer harness for schema-descriptor decoding (POD layout, video config).
// Built only with -DNEXIGEN_BUILD_FUZZERS=ON (Clang).
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <nexigen/com/schema/schema_descriptor.hpp>
#include <nexigen/com/video/video_stream_config.hpp>
#include <nexigen/core/integrity/crc32c.hpp>
#include <nexigen/recorder/payload_decoder.hpp>

namespace com = nexigen::com;
namespace core = nexigen::core;
namespace recorder = nexigen::recorder;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size == 0U) {
        return 0;
    }
    const std::span<const std::uint8_t> bytes(data, size);
    const std::vector<recorder::DatasetField> fields{};
    const std::span<const std::byte> payload(reinterpret_cast<const std::byte*>(data), size);

    constexpr std::array<std::string_view, 4> encodings{"nexigen.pod.v1", "jsonschema", "protobuf",
                                                        "flatbuffer"};
    static_cast<void>(
        recorder::decode_payload(encodings[data[0] % encodings.size()], bytes, fields, payload));

    com::SchemaDescriptor descriptor;
    const std::size_t take = std::min<std::size_t>(size, descriptor.data.size());
    std::copy_n(data, take, descriptor.data.begin());
    descriptor.data_size = static_cast<std::uint32_t>(take);
    descriptor.data_crc32c = core::integrity::crc32c(
        std::span<const std::uint8_t>(descriptor.data.data(), descriptor.data_size));
    static_cast<void>(com::parse_video_stream_config_descriptor(descriptor));
    return 0;
}
