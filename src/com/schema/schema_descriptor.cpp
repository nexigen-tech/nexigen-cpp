// nexigen::com — compiled schema-descriptor diagnostics and JSON writer (change
// com-compiled-units, task 3.3). Cold path only; the header declares the
// surface and keeps the trivially-copyable layout.
#include <nexigen/com/schema/schema_descriptor.hpp>

#include <algorithm>
#include <cstring>
#include <format>
#include <span>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/core/integrity/crc32c.hpp>

namespace nexigen::com {

std::string SchemaDescriptor::to_string() const {
    return std::format("SchemaDescriptor(name={}, encoding={}, bytes={}, crc=0x{:08X})",
                       name_view(), encoding_view(), data_size, data_crc32c);
}

std::string to_string(const SchemaDescriptor& descriptor) {
    return descriptor.to_string();
}

SchemaDescriptor make_schema_descriptor(std::string_view name, std::string_view encoding,
                                        std::string_view data) noexcept {
    SchemaDescriptor descriptor{};
    const std::size_t name_len = std::min(name.size(), kSchemaNameBytes - 1U);
    std::memcpy(descriptor.name, name.data(), name_len);
    const std::size_t encoding_len = std::min(encoding.size(), kSchemaEncodingBytes - 1U);
    std::memcpy(descriptor.encoding, encoding.data(), encoding_len);
    const std::size_t data_len = std::min(data.size(), kSchemaDescriptorDataBytes);
    std::memcpy(descriptor.data.data(), data.data(), data_len);
    descriptor.data_size = static_cast<std::uint32_t>(data_len);
    descriptor.data_crc32c =
        core::integrity::crc32c(std::span<const std::uint8_t>(descriptor.data.data(), data_len));
    return descriptor;
}

void to_json(nlohmann::json& j, const SchemaDescriptor& descriptor) {
    j = nlohmann::json{{"name", std::string(descriptor.name_view())},
                       {"encoding", std::string(descriptor.encoding_view())},
                       {"data_size", descriptor.data_size},
                       {"data_crc32c", descriptor.data_crc32c}};
}

} // namespace nexigen::com
