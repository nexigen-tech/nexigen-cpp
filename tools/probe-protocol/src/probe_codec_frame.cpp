// nexigen::tools::probe::protocol — frame header and frame bounds codecs.
#include "probe_codec_util.hpp"
#include <cstring>

namespace nexigen::tools::probe::protocol::detail {

bool put_struct_ProbeFrameHeader(std::span<std::uint8_t> out, std::size_t& pos,
                                 const ProbeFrameHeader& v) noexcept {
    put_u32(out, pos, v.magic);
    put_u16(out, pos, v.kind);
    put_u16(out, pos, v.flags);
    put_u32(out, pos, v.schema_version);
    put_u32(out, pos, v.payload_size);
    put_u64(out, pos, v.sequence);
    put_u64(out, pos, v.request_id);
    return true;
}
bool get_struct_ProbeFrameHeader(std::span<const std::uint8_t> in, std::size_t& pos,
                                 ProbeFrameHeader& v) noexcept {
    v.magic = get_u32(in, pos);
    v.kind = get_u16(in, pos);
    v.flags = get_u16(in, pos);
    v.schema_version = get_u32(in, pos);
    v.payload_size = get_u32(in, pos);
    v.sequence = get_u64(in, pos);
    v.request_id = get_u64(in, pos);
    return true;
}

} // namespace nexigen::tools::probe::protocol::detail

namespace nexigen::tools::probe::protocol {

namespace {

bool valid_message_kind(std::uint16_t raw) noexcept {
    return raw <= static_cast<std::uint16_t>(ProbeMessageKind::Bye);
}

} // namespace

using namespace detail;

core::Status encode_probe_frame_header(std::span<std::uint8_t> out,
                                       const ProbeFrameHeader& value) noexcept {
    if (out.size() < 32) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeFrameHeader(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 32) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_frame_header(std::span<const std::uint8_t> bytes,
                                       ProbeFrameHeader& value) noexcept {
    if (bytes.size() != 32) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeFrameHeader tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeFrameHeader(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 32) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_frame_header(std::span<std::uint8_t> out, const ProbeFrameHeader& header,
                                 std::uint32_t max_payload_bytes) noexcept {
    if (out.size() < probe_frame_header_size) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (header.magic != probe_frame_magic || header.schema_version != probe_schema_version ||
        !valid_message_kind(header.kind) || header.payload_size > max_payload_bytes ||
        header.payload_size > probe_hard_max_payload_bytes) {
        return std::unexpected(core::ErrorCode::CorruptData);
    }
    return encode_probe_frame_header(out, header);
}

core::Result<ProbeFrameHeader, ProbeErrorCode>
decode_frame_header(std::span<const std::uint8_t> bytes, std::uint32_t max_payload_bytes) noexcept {
    if (bytes.size() != probe_frame_header_size) {
        return std::unexpected(ProbeErrorCode::InvalidPayload);
    }
    ProbeFrameHeader header{};
    if (!decode_probe_frame_header(bytes, header)) {
        return std::unexpected(ProbeErrorCode::InvalidPayload);
    }
    if (header.magic != probe_frame_magic) {
        return std::unexpected(ProbeErrorCode::InvalidPayload);
    }
    if (header.schema_version != probe_schema_version) {
        return std::unexpected(ProbeErrorCode::Unsupported);
    }
    if (!valid_message_kind(header.kind)) {
        return std::unexpected(ProbeErrorCode::Unsupported);
    }
    if (header.payload_size > max_payload_bytes ||
        header.payload_size > probe_hard_max_payload_bytes) {
        return std::unexpected(ProbeErrorCode::InvalidPayload);
    }
    return header;
}

core::Status encode_frame(std::span<std::uint8_t> out, const ProbeFrameHeader& header,
                          std::span<const std::uint8_t> payload,
                          std::uint32_t max_payload_bytes) noexcept {
    if (out.size() < probe_frame_header_size + payload.size()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    ProbeFrameHeader framed = header;
    framed.magic = probe_frame_magic;
    framed.payload_size = static_cast<std::uint32_t>(payload.size());
    const auto status =
        encode_frame_header(out.first(probe_frame_header_size), framed, max_payload_bytes);
    if (!status) {
        return status;
    }
    if (!payload.empty()) {
        std::memcpy(out.data() + probe_frame_header_size, payload.data(), payload.size());
    }
    return {};
}

core::Status decode_frame(std::span<const std::uint8_t> bytes, std::uint32_t max_payload_bytes,
                          ProbeFrameHeader& header, std::span<std::uint8_t> payload_out,
                          std::size_t& payload_size) noexcept {
    if (bytes.size() < probe_frame_header_size) {
        return std::unexpected(core::ErrorCode::CorruptData);
    }
    const auto decoded =
        decode_frame_header(bytes.first(probe_frame_header_size), max_payload_bytes);
    if (!decoded) {
        return std::unexpected(core::ErrorCode::CorruptData);
    }
    header = *decoded;
    payload_size = header.payload_size;
    if (bytes.size() != probe_frame_header_size + payload_size ||
        payload_out.size() < payload_size) {
        return std::unexpected(core::ErrorCode::CorruptData);
    }
    if (payload_size > 0) {
        std::memcpy(payload_out.data(), bytes.data() + probe_frame_header_size, payload_size);
    }
    return {};
}

} // namespace nexigen::tools::probe::protocol
