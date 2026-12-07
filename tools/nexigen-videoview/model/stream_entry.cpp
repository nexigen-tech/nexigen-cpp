// nexigen-videoview — stream-list entry serialization (change video-streams).
#include "stream_entry.hpp"

namespace nexigen::videoview {

namespace {

void read_string_field(const nlohmann::json& j, const char* key, std::string& out) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_string()) {
        out = it->get<std::string>();
    }
}

template <class T> void read_uint_field(const nlohmann::json& j, const char* key, T& out) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_number_unsigned()) {
        out = static_cast<T>(it->get<std::uint64_t>());
    }
}

void read_kind(const nlohmann::json& j, StreamKind& out) {
    const auto it = j.find("kind");
    if (it != j.end() && it->is_string()) {
        static_cast<void>(from_string(it->get_ref<const std::string&>(), out));
    }
}

void read_codec(const nlohmann::json& j, recorder::VideoCodec& out) {
    const auto it = j.find("codec");
    if (it != j.end() && it->is_string()) {
        static_cast<void>(recorder::from_string(it->get_ref<const std::string&>(), out));
    }
}

void read_bitstream(const nlohmann::json& j, recorder::BitstreamFormat& out) {
    const auto it = j.find("bitstream");
    if (it != j.end() && it->is_string()) {
        static_cast<void>(recorder::from_string(it->get_ref<const std::string&>(), out));
    }
}

void read_bool_field(const nlohmann::json& j, const char* key, bool& out) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_boolean()) {
        out = it->get<bool>();
    }
}

} // namespace

std::string StreamEntry::to_string() const {
    return std::format("StreamEntry(name={}, alias={}, kind={}, codec={}, bitstream={}, {}x{}, "
                       "records={}, capture=[{}, {}], last_seen={}, duplicate={})",
                       name, alias, videoview::to_string(kind), recorder::to_string(codec),
                       recorder::to_string(bitstream), width, height, records, first_event_ns,
                       last_event_ns, last_seen_ns, duplicate ? "true" : "false");
}

void to_json(nlohmann::json& j, const StreamEntry& entry) {
    j = nlohmann::json{{"name", entry.name},
                       {"alias", entry.alias},
                       {"kind", entry.kind},
                       {"codec", entry.codec},
                       {"bitstream", entry.bitstream},
                       {"width", entry.width},
                       {"height", entry.height},
                       {"records", entry.records},
                       {"first_event_ns", entry.first_event_ns},
                       {"last_event_ns", entry.last_event_ns},
                       {"last_seen_ns", entry.last_seen_ns},
                       {"duplicate", entry.duplicate}};
}

void from_json(const nlohmann::json& j, StreamEntry& entry) noexcept {
    if (!j.is_object()) {
        return;
    }
    read_string_field(j, "name", entry.name);
    read_string_field(j, "alias", entry.alias);
    read_kind(j, entry.kind);
    read_codec(j, entry.codec);
    read_bitstream(j, entry.bitstream);
    read_uint_field(j, "width", entry.width);
    read_uint_field(j, "height", entry.height);
    read_uint_field(j, "records", entry.records);
    read_uint_field(j, "first_event_ns", entry.first_event_ns);
    read_uint_field(j, "last_event_ns", entry.last_event_ns);
    read_uint_field(j, "last_seen_ns", entry.last_seen_ns);
    read_bool_field(j, "duplicate", entry.duplicate);
}

} // namespace nexigen::videoview
