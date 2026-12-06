// nexigen::com — producer-announced payload schema descriptor
// (change recorder-suite-scoped-capture).
//
// A fixed-size, trivially-copyable descriptor an event producer announces on a
// companion schema channel so a type-agnostic consumer (the recorder) can embed
// the schema and later decode the payload into fields. Fixed size keeps it a
// valid `EventPayload` (shared-memory message). The descriptor DATA is capped:
// a codegen source (tracked TODO) will emit these descriptors; the fixed cap is
// the proof-of-concept bound.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

#include <nlohmann/json.hpp>

#include <nexigen/core/integrity/crc32c.hpp>

namespace nexigen::com {

/// @brief Capacity of `SchemaDescriptor::name`.
inline constexpr std::size_t kSchemaNameBytes = 64;
/// @brief Capacity of `SchemaDescriptor::encoding`.
inline constexpr std::size_t kSchemaEncodingBytes = 24;
/// @brief Capacity of the inline descriptor bytes.
///
/// Fits every first-class event layout: `CanChannelStatus` needs 991 bytes of
/// `nexigen.pod.v1` JSON, while `CanMessageBatch` needs 456.
inline constexpr std::size_t kSchemaDescriptorDataBytes = 1024;

/// @brief Fixed-size payload-schema descriptor announced by a producer.
///
/// Carries the payload type name, the descriptor encoding (`jsonschema`,
/// `protobuf`, `flatbuffer`, `nexigen.pod.v1`), the descriptor bytes (bounded),
/// and a CRC-32C over those bytes. Trivially copyable, so it is a valid
/// `EventPayload` and travels through the ordinary event channel.
///
/// @note The fixed `data` cap is the proof-of-concept bound; the codegen source
///       (tracked as follow-up) will emit these descriptors.
struct alignas(8) SchemaDescriptor {
    char name[kSchemaNameBytes]{};         ///< Payload type name, NUL-terminated.
    char encoding[kSchemaEncodingBytes]{}; ///< Descriptor encoding, NUL-terminated.
    std::uint32_t data_size{0};            ///< Bytes of `data` that are valid.
    std::array<std::uint8_t, kSchemaDescriptorDataBytes> data{}; ///< Descriptor bytes.
    std::uint32_t data_crc32c{0}; ///< CRC-32C over the first `data_size` bytes.

    /// @brief Payload type name as text.
    /// @return View over the leading non-NUL bytes of `name`.
    [[nodiscard]] std::string_view name_view() const noexcept {
        const std::size_t n = std::char_traits<char>::length(name);
        return std::string_view(name, n);
    }

    /// @brief Encoding as text.
    /// @return View over the leading non-NUL bytes of `encoding`.
    [[nodiscard]] std::string_view encoding_view() const noexcept {
        const std::size_t n = std::char_traits<char>::length(encoding);
        return std::string_view(encoding, n);
    }

    /// @brief Descriptor bytes.
    /// @return View over the first `data_size` bytes of `data`.
    [[nodiscard]] std::span<const std::uint8_t> bytes() const noexcept {
        return std::span<const std::uint8_t>(data.data(), data_size);
    }

    /// @brief Cold-path diagnostic rendering.
    /// @return `SchemaDescriptor(name=..., encoding=..., bytes=..., crc=0x...)`.
    [[nodiscard]] std::string to_string() const {
        return std::format("SchemaDescriptor(name={}, encoding={}, bytes={}, crc=0x{:08X})",
                           name_view(), encoding_view(), data_size, data_crc32c);
    }
};

static_assert(std::is_trivially_copyable_v<SchemaDescriptor>,
              "SchemaDescriptor must be trivially copyable (EventPayload)");

/// @brief Free diagnostic helper mirroring `SchemaDescriptor::to_string`.
[[nodiscard]] inline std::string to_string(const SchemaDescriptor& descriptor) {
    return descriptor.to_string();
}

/// @brief Build a schema descriptor from a name, encoding, and descriptor bytes.
///
/// Copies the name and encoding into the fixed buffers (truncating at capacity),
/// stores the descriptor document, and computes its CRC-32C. Producers call this
/// with a `nexigen.pod.v1` field-layout document (see `schema_layout.hpp`).
///
/// @param name Payload type name; must fit `kSchemaNameBytes`.
/// @param encoding Descriptor encoding (`jsonschema`, `nexigen.pod.v1`, ...).
/// @param data Descriptor document bytes; must fit `kSchemaDescriptorDataBytes`.
/// @return The filled descriptor. The caller bounds its inputs so nothing is
///         silently truncated.
/// @note Cold path; allocates nothing and never throws.
[[nodiscard]] inline SchemaDescriptor make_schema_descriptor(std::string_view name,
                                                             std::string_view encoding,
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

/// @brief ADL JSON writer for a schema descriptor.
inline void to_json(nlohmann::json& j, const SchemaDescriptor& descriptor) {
    j = nlohmann::json{{"name", std::string(descriptor.name_view())},
                       {"encoding", std::string(descriptor.encoding_view())},
                       {"data_size", descriptor.data_size},
                       {"data_crc32c", descriptor.data_crc32c}};
}

} // namespace nexigen::com

/// @brief `std::formatter` for `SchemaDescriptor`.
template <>
struct std::formatter<nexigen::com::SchemaDescriptor> : std::formatter<std::string_view> {
    template <class Ctx>
    auto format(const nexigen::com::SchemaDescriptor& descriptor, Ctx& ctx) const {
        const std::string text = descriptor.to_string();
        return std::formatter<std::string_view>::format(text, ctx);
    }
};
