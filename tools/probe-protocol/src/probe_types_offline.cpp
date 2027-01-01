// nexigen::tools::probe::protocol — cold-path diagnostics and JSON.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/json_field.hpp>

#include "nexigen/tools/probe/protocol/probe_codec.hpp"

#include "nexigen/tools/probe/protocol/probe_frame_header.hpp"
#include "nexigen/tools/probe/protocol/probe_offline_snapshot_header.hpp"
#include "nexigen/tools/probe/protocol/probe_offline_record_header.hpp"
#include "probe_types_util.hpp"

namespace nexigen::tools::probe::protocol {

using namespace detail;

std::string ProbeFrameHeader::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeFrameHeader& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeFrameHeader& v) {
    j = nlohmann::json::object();
    j["magic"] = v.magic;
    j["kind"] = v.kind;
    j["flags"] = v.flags;
    j["schema_version"] = v.schema_version;
    j["payload_size"] = v.payload_size;
    j["sequence"] = v.sequence;
    j["request_id"] = v.request_id;
}
namespace {
bool parse_ProbeFrameHeader_part0(const json& j, ProbeFrameHeader& tmp) noexcept {
    if (!json_u32(j, "magic", tmp.magic)) return false;
    if (!json_u16(j, "kind", tmp.kind)) return false;
    if (!json_u16(j, "flags", tmp.flags)) return false;
    if (!json_u32(j, "schema_version", tmp.schema_version)) return false;
    if (!json_u32(j, "payload_size", tmp.payload_size)) return false;
    if (!json_u64(j, "sequence", tmp.sequence)) return false;
    if (!json_u64(j, "request_id", tmp.request_id)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeFrameHeader& v) noexcept {
    if (!j.is_object()) return;
    ProbeFrameHeader tmp = v;
    if (!parse_ProbeFrameHeader_part0(j, tmp)) return;
    v = tmp;
}

std::string ProbeOfflineSnapshotHeader::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeOfflineSnapshotHeader& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeOfflineSnapshotHeader& v) {
    j = nlohmann::json::object();
    j["magic"] = v.magic;
    j["format_version"] = v.format_version;
    j["header_size"] = v.header_size;
    j["schema_version"] = v.schema_version;
    j["flags"] = v.flags;
    j["created_mono_ns"] = v.created_mono_ns;
    j["created_utc_ns"] = v.created_utc_ns;
    j["record_count"] = v.record_count;
    j["payload_bytes"] = v.payload_bytes;
    j["max_bytes"] = v.max_bytes;
    j["header_crc32c"] = v.header_crc32c;
}
namespace {
bool parse_ProbeOfflineSnapshotHeader_part0(const json& j,
                                            ProbeOfflineSnapshotHeader& tmp) noexcept {
    if (!json_u32(j, "magic", tmp.magic)) return false;
    if (!json_u16(j, "format_version", tmp.format_version)) return false;
    if (!json_u16(j, "header_size", tmp.header_size)) return false;
    if (!json_u32(j, "schema_version", tmp.schema_version)) return false;
    if (!json_u32(j, "flags", tmp.flags)) return false;
    if (!json_i64(j, "created_mono_ns", tmp.created_mono_ns)) return false;
    if (!json_u64(j, "created_utc_ns", tmp.created_utc_ns)) return false;
    if (!json_u64(j, "record_count", tmp.record_count)) return false;
    return true;
}
} // namespace
namespace {
bool parse_ProbeOfflineSnapshotHeader_part1(const json& j,
                                            ProbeOfflineSnapshotHeader& tmp) noexcept {
    if (!json_u64(j, "payload_bytes", tmp.payload_bytes)) return false;
    if (!json_u64(j, "max_bytes", tmp.max_bytes)) return false;
    if (!json_u32(j, "header_crc32c", tmp.header_crc32c)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeOfflineSnapshotHeader& v) noexcept {
    if (!j.is_object()) return;
    ProbeOfflineSnapshotHeader tmp = v;
    if (!parse_ProbeOfflineSnapshotHeader_part0(j, tmp)) return;
    if (!parse_ProbeOfflineSnapshotHeader_part1(j, tmp)) return;
    v = tmp;
}

std::string ProbeOfflineRecordHeader::to_string() const {
    nlohmann::json j;
    to_json(j, *this);
    return j.dump();
}
std::string to_string(const ProbeOfflineRecordHeader& value) {
    return value.to_string();
}
void to_json(nlohmann::json& j, const ProbeOfflineRecordHeader& v) {
    j = nlohmann::json::object();
    j["record_type"] = v.record_type;
    j["flags"] = v.flags;
    j["payload_size"] = v.payload_size;
    j["payload_crc32c"] = v.payload_crc32c;
    j["sequence"] = v.sequence;
}
namespace {
bool parse_ProbeOfflineRecordHeader_part0(const json& j, ProbeOfflineRecordHeader& tmp) noexcept {
    if (!json_u16(j, "record_type", tmp.record_type)) return false;
    if (!json_u16(j, "flags", tmp.flags)) return false;
    if (!json_u32(j, "payload_size", tmp.payload_size)) return false;
    if (!json_u32(j, "payload_crc32c", tmp.payload_crc32c)) return false;
    if (!json_u32(j, "sequence", tmp.sequence)) return false;
    return true;
}
} // namespace
void from_json(const nlohmann::json& j, ProbeOfflineRecordHeader& v) noexcept {
    if (!j.is_object()) return;
    ProbeOfflineRecordHeader tmp = v;
    if (!parse_ProbeOfflineRecordHeader_part0(j, tmp)) return;
    v = tmp;
}

} // namespace nexigen::tools::probe::protocol
