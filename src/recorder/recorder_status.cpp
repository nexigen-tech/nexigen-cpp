// nexigen::recorder — compiled status snapshot diagnostics and JSON.
#include <nexigen/recorder/recorder_status.hpp>

#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>

namespace nexigen::recorder {

namespace {

[[nodiscard]] bool read_status_version(const nlohmann::json& j, std::uint16_t& out) noexcept {
    return nexigen::core::json_field::read_optional_unsigned(j, "version", out);
}

[[nodiscard]] bool read_state(const nlohmann::json& j, RecorderState& out) noexcept {
    const auto it = j.find("state");
    if (it == j.end()) {
        return true;
    }
    if (!it->is_string()) {
        return false;
    }
    RecorderState parsed = out;
    if (!from_string(it->get<std::string>(), parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

[[nodiscard]] bool read_counters(const nlohmann::json& j, RecorderStatus& out) noexcept {
    using nexigen::core::json_field::read_optional_unsigned;
    return read_optional_unsigned(j, "heartbeat_seq", out.heartbeat_seq) &&
           read_optional_unsigned(j, "started_mono_ns", out.started_mono_ns) &&
           read_optional_unsigned(j, "stream_mask", out.stream_mask) &&
           read_optional_unsigned(j, "records_written", out.records_written) &&
           read_optional_unsigned(j, "duplicates_skipped", out.duplicates_skipped) &&
           read_optional_unsigned(j, "gaps_written", out.gaps_written) &&
           read_optional_unsigned(j, "io_errors", out.io_errors);
}

} // namespace

std::string RecorderStatus::to_string() const {
    return "RecorderStatus(version=" + std::to_string(version) +
           ", state=" + std::string(nexigen::recorder::to_string(state)) +
           ", session_id=" + std::string(session_id_text()) +
           ", heartbeat_seq=" + std::to_string(heartbeat_seq) +
           ", started_mono_ns=" + std::to_string(started_mono_ns) +
           ", stream_mask=" + std::to_string(stream_mask) +
           ", records_written=" + std::to_string(records_written) +
           ", duplicates_skipped=" + std::to_string(duplicates_skipped) +
           ", gaps_written=" + std::to_string(gaps_written) +
           ", io_errors=" + std::to_string(io_errors) +
           ", time_base_attached=" + (time_base_attached ? "true" : "false") + ")";
}

std::string to_string(const RecorderStatus& status) {
    return status.to_string();
}

void to_json(nlohmann::json& j, const RecorderStatus& status) {
    j = nlohmann::json{{"version", status.version},
                       {"state", status.state},
                       {"session_id", std::string(status.session_id_text())},
                       {"heartbeat_seq", status.heartbeat_seq},
                       {"started_mono_ns", status.started_mono_ns},
                       {"stream_mask", status.stream_mask},
                       {"records_written", status.records_written},
                       {"duplicates_skipped", status.duplicates_skipped},
                       {"gaps_written", status.gaps_written},
                       {"io_errors", status.io_errors},
                       {"time_base_attached", status.time_base_attached}};
}

void from_json(const nlohmann::json& j, RecorderStatus& status) noexcept {
    if (!j.is_object()) {
        return;
    }
    RecorderStatus parsed = status;
    std::string session_id(parsed.session_id_text());
    if (!nexigen::core::json_field::read_optional_string(j, "session_id", session_id) ||
        !read_status_version(j, parsed.version) || !read_state(j, parsed.state) ||
        !read_counters(j, parsed) ||
        !nexigen::core::json_field::read_optional_bool(j, "time_base_attached",
                                                       parsed.time_base_attached)) {
        return;
    }
    parsed.set_session_id(session_id);
    status = parsed;
}

} // namespace nexigen::recorder
