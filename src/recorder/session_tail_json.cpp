// nexigen::recorder — compiled diagnostics and JSON for SessionTail types.
#include <nexigen/recorder/session_tail.hpp>

#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>

namespace nexigen::recorder {

namespace {

[[nodiscard]] bool read_optional_bool_field(const nlohmann::json& j, const char* key,
                                            bool& out) noexcept {
    return core::json_field::read_optional_bool(j, key, out);
}

template <class Enum>
[[nodiscard]] bool read_optional_enum_field(const nlohmann::json& j, const char* key,
                                            Enum& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        return false;
    }
    Enum parsed = out;
    if (!from_string(std::string_view(*text), parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

[[nodiscard]] bool parse_config(const nlohmann::json& j, SessionTailConfig& config) noexcept {
    if (!j.is_object()) {
        return false;
    }
    SessionTailConfig parsed = config;
    if (!core::json_field::read_optional_unsigned(j, "max_records_per_poll",
                                                  parsed.max_records_per_poll) ||
        !core::json_field::read_optional_unsigned(j, "max_bytes_per_poll",
                                                  parsed.max_bytes_per_poll) ||
        !read_optional_bool_field(j, "decode_payloads", parsed.decode_payloads) ||
        !read_optional_bool_field(j, "follow_rotations", parsed.follow_rotations)) {
        return false;
    }
    if (!parsed.validate().has_value()) {
        return false;
    }
    config = parsed;
    return true;
}

[[nodiscard]] bool parse_gap(const nlohmann::json& j, TailGap& gap) noexcept {
    if (!j.is_object()) {
        return false;
    }
    TailGap parsed = gap;
    if (!core::json_field::read_optional_unsigned(j, "segment_seq", parsed.segment_seq) ||
        !core::json_field::read_optional_unsigned(j, "channel_id", parsed.channel_id) ||
        !core::json_field::read_optional_unsigned(j, "offset", parsed.offset) ||
        !core::json_field::read_optional_unsigned(j, "first_lost_sequence",
                                                  parsed.first_lost_sequence) ||
        !core::json_field::read_optional_unsigned(j, "lost_count", parsed.lost_count) ||
        !read_optional_enum_field(j, "reason", parsed.reason)) {
        return false;
    }
    gap = parsed;
    return true;
}

[[nodiscard]] bool parse_status(const nlohmann::json& j, SessionTailStatus& status) noexcept {
    if (!j.is_object()) {
        return false;
    }
    SessionTailStatus parsed = status;
    std::string session_id{parsed.session_id_text()};
    std::uint64_t segment_seq = parsed.current_segment_seq;
    std::uint64_t flags = parsed.flags;
    if (!core::json_field::read_optional_string(j, "session_id", session_id) ||
        session_id.size() > sizeof(parsed.session_id) ||
        !core::json_field::read_optional_unsigned(j, "current_segment_seq", segment_seq) ||
        !core::json_field::read_optional_unsigned(j, "flags", flags) ||
        !core::json_field::read_optional_unsigned(j, "records_emitted", parsed.records_emitted) ||
        !core::json_field::read_optional_unsigned(j, "gaps_emitted", parsed.gaps_emitted) ||
        !core::json_field::read_optional_unsigned(j, "bytes_read", parsed.bytes_read) ||
        !core::json_field::read_optional_unsigned(j, "last_commit_mono_ns",
                                                  parsed.last_commit_mono_ns) ||
        !core::json_field::read_optional_unsigned(j, "pending_tail_bytes",
                                                  parsed.pending_tail_bytes) ||
        !core::json_field::read_optional_unsigned(j, "polls", parsed.polls) ||
        segment_seq > 0xFFFFFFFFULL || flags > 0xFFFFFFFFULL) {
        return false;
    }
    parsed.current_segment_seq = static_cast<std::uint32_t>(segment_seq);
    parsed.flags = static_cast<std::uint32_t>(flags);
    parsed.set_session_id(session_id);
    status = parsed;
    return true;
}

} // namespace

std::string SessionTailRecord::to_string() const {
    return std::format(
        "SessionTailRecord(type={}, channel={}, payload_bytes={}, sequence={}, offset={}, "
        "has_decoded={}, decoded_kind={}, error={})",
        static_cast<unsigned>(header.type), header.channel_id, payload.size(), header.sequence,
        offset, has_decoded, (decoded.kind == PayloadKind::Json ? "Json" : "Opaque"), error);
}

core::Status SessionTailConfig::validate() const noexcept {
    if (max_records_per_poll == 0U || max_bytes_per_poll == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    if (max_records_per_poll > 0x7FFFFFFFU || max_bytes_per_poll < sizeof(RecordHeader) ||
        max_bytes_per_poll > 0x7FFFFFFFU) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

std::string SessionTailConfig::to_string() const {
    return std::format(
        "SessionTailConfig(max_records_per_poll={}, max_bytes_per_poll={}, decode_payloads={}, "
        "follow_rotations={})",
        max_records_per_poll, max_bytes_per_poll, decode_payloads, follow_rotations);
}

void to_json(nlohmann::json& j, const SessionTailConfig& config) {
    j = nlohmann::json{{"max_records_per_poll", config.max_records_per_poll},
                       {"max_bytes_per_poll", config.max_bytes_per_poll},
                       {"decode_payloads", config.decode_payloads},
                       {"follow_rotations", config.follow_rotations}};
}

void from_json(const nlohmann::json& j, SessionTailConfig& config) noexcept {
    SessionTailConfig parsed = config;
    if (parse_config(j, parsed)) {
        config = parsed;
    }
}

std::string TailGap::to_string() const {
    return std::format("TailGap(segment_seq={}, channel_id={}, offset={}, first_lost_sequence={}, "
                       "lost_count={}, reason={})",
                       segment_seq, channel_id, offset, first_lost_sequence, lost_count,
                       nexigen::recorder::to_string(reason));
}

void to_json(nlohmann::json& j, const TailGap& gap) {
    j = nlohmann::json{
        {"segment_seq", gap.segment_seq}, {"channel_id", gap.channel_id},
        {"offset", gap.offset},           {"first_lost_sequence", gap.first_lost_sequence},
        {"lost_count", gap.lost_count},   {"reason", gap.reason}};
}

void from_json(const nlohmann::json& j, TailGap& gap) noexcept {
    TailGap parsed = gap;
    if (parse_gap(j, parsed)) {
        gap = parsed;
    }
}

std::string SessionTailStatus::to_string() const {
    return std::format(
        "SessionTailStatus(session_id={}, current_segment_seq={}, flags={}, closed={}, "
        "corrupt={}, unavailable={}, end_reached={}, records_emitted={}, gaps_emitted={}, "
        "bytes_read={}, last_commit_mono_ns={}, pending_tail_bytes={}, polls={})",
        session_id_text(), current_segment_seq, flags, closed(), corrupt(), unavailable(),
        end_reached(), records_emitted, gaps_emitted, bytes_read, last_commit_mono_ns,
        pending_tail_bytes, polls);
}

void to_json(nlohmann::json& j, const SessionTailStatus& status) {
    j = nlohmann::json{{"session_id", std::string(status.session_id_text())},
                       {"current_segment_seq", status.current_segment_seq},
                       {"flags", status.flags},
                       {"closed", status.closed()},
                       {"corrupt", status.corrupt()},
                       {"unavailable", status.unavailable()},
                       {"end_reached", status.end_reached()},
                       {"records_emitted", status.records_emitted},
                       {"gaps_emitted", status.gaps_emitted},
                       {"bytes_read", status.bytes_read},
                       {"last_commit_mono_ns", status.last_commit_mono_ns},
                       {"pending_tail_bytes", status.pending_tail_bytes},
                       {"polls", status.polls}};
}

void from_json(const nlohmann::json& j, SessionTailStatus& status) noexcept {
    SessionTailStatus parsed = status;
    if (parse_status(j, parsed)) {
        status = parsed;
    }
}

} // namespace nexigen::recorder
