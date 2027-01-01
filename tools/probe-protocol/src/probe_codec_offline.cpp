// nexigen::tools::probe::protocol — offline snapshot header and record header codecs.
#include "probe_codec_util.hpp"

namespace nexigen::tools::probe::protocol::detail {

bool put_struct_ProbeOfflineSnapshotHeader(std::span<std::uint8_t> out, std::size_t& pos,
                                           const ProbeOfflineSnapshotHeader& v) noexcept {
    put_u32(out, pos, v.magic);
    put_u16(out, pos, v.format_version);
    put_u16(out, pos, v.header_size);
    put_u32(out, pos, v.schema_version);
    put_u32(out, pos, v.flags);
    put_i64(out, pos, v.created_mono_ns);
    put_u64(out, pos, v.created_utc_ns);
    put_u64(out, pos, v.record_count);
    put_u64(out, pos, v.payload_bytes);
    put_u64(out, pos, v.max_bytes);
    put_u32(out, pos, v.header_crc32c);
    put_bytes(out, pos, &v.reserved, 4);
    return true;
}
bool get_struct_ProbeOfflineSnapshotHeader(std::span<const std::uint8_t> in, std::size_t& pos,
                                           ProbeOfflineSnapshotHeader& v) noexcept {
    v.magic = get_u32(in, pos);
    v.format_version = get_u16(in, pos);
    v.header_size = get_u16(in, pos);
    v.schema_version = get_u32(in, pos);
    v.flags = get_u32(in, pos);
    v.created_mono_ns = get_i64(in, pos);
    v.created_utc_ns = get_u64(in, pos);
    v.record_count = get_u64(in, pos);
    v.payload_bytes = get_u64(in, pos);
    v.max_bytes = get_u64(in, pos);
    v.header_crc32c = get_u32(in, pos);
    get_bytes(in, pos, &v.reserved, 4);
    return true;
}

bool put_struct_ProbeOfflineRecordHeader(std::span<std::uint8_t> out, std::size_t& pos,
                                         const ProbeOfflineRecordHeader& v) noexcept {
    put_u16(out, pos, v.record_type);
    put_u16(out, pos, v.flags);
    put_u32(out, pos, v.payload_size);
    put_u32(out, pos, v.payload_crc32c);
    put_u32(out, pos, v.sequence);
    return true;
}
bool get_struct_ProbeOfflineRecordHeader(std::span<const std::uint8_t> in, std::size_t& pos,
                                         ProbeOfflineRecordHeader& v) noexcept {
    v.record_type = get_u16(in, pos);
    v.flags = get_u16(in, pos);
    v.payload_size = get_u32(in, pos);
    v.payload_crc32c = get_u32(in, pos);
    v.sequence = get_u32(in, pos);
    return true;
}

} // namespace nexigen::tools::probe::protocol::detail

namespace nexigen::tools::probe::protocol {

using namespace detail;

core::Status
encode_probe_offline_snapshot_header(std::span<std::uint8_t> out,
                                     const ProbeOfflineSnapshotHeader& value) noexcept {
    if (out.size() < 64) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeOfflineSnapshotHeader(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 64) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_offline_snapshot_header(std::span<const std::uint8_t> bytes,
                                                  ProbeOfflineSnapshotHeader& value) noexcept {
    if (bytes.size() != 64) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeOfflineSnapshotHeader tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeOfflineSnapshotHeader(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 64) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

core::Status encode_probe_offline_record_header(std::span<std::uint8_t> out,
                                                const ProbeOfflineRecordHeader& value) noexcept {
    if (out.size() < 16) return std::unexpected(core::ErrorCode::InvalidArgument);
    std::size_t pos = 0;
    if (!put_struct_ProbeOfflineRecordHeader(out, pos, value))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 16) return std::unexpected(core::ErrorCode::SystemError);
    return {};
}
core::Status decode_probe_offline_record_header(std::span<const std::uint8_t> bytes,
                                                ProbeOfflineRecordHeader& value) noexcept {
    if (bytes.size() != 16) return std::unexpected(core::ErrorCode::CorruptData);
    ProbeOfflineRecordHeader tmp{};
    std::size_t pos = 0;
    if (!get_struct_ProbeOfflineRecordHeader(bytes, pos, tmp))
        return std::unexpected(core::ErrorCode::CorruptData);
    if (pos != 16) return std::unexpected(core::ErrorCode::SystemError);
    value = tmp;
    return {};
}

} // namespace nexigen::tools::probe::protocol
