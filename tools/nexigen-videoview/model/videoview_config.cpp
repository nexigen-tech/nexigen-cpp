// nexigen-videoview — configuration implementation (change video-streams).
#include "videoview_config.hpp"
#include <nexigen/runtime/thread_management_json.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace nexigen::videoview {

namespace {

[[nodiscard]] std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value == nullptr ? std::string{} : std::string{value};
}

void read_string_field(const nlohmann::json& j, const char* key, std::string& out) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_string()) {
        out = it->get<std::string>();
    }
}

template <class T> void read_uint_field(const nlohmann::json& j, const char* key, T& out) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_number_unsigned()) {
        out = it->get<T>();
    }
}

template <class T> void read_object_field(const nlohmann::json& j, const char* key, T& out) {
    const auto it = j.find(key);
    if (it != j.end() && it->is_object()) {
        from_json(*it, out);
    }
}

void read_aliases(const nlohmann::json& j, std::vector<AliasEntry>& aliases) {
    const auto it = j.find("aliases");
    if (it == j.end() || !it->is_array()) {
        return;
    }
    aliases.clear();
    for (const auto& entry : *it) {
        if (entry.is_object()) {
            aliases.push_back(entry.get<AliasEntry>());
        }
    }
}

} // namespace

nexigen::core::Status VideoViewConfig::validate() const noexcept {
    if (service_name.empty() || max_streams == 0U || !resources.valid()) {
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    return {};
}

std::string VideoViewConfig::to_string() const {
    return std::format("VideoViewConfig(service={}, max_streams={}, ttl_ns={}, storm_rate={}, "
                       "capture_thread={}, decode_thread={}, aliases={}, resources={}, state={})",
                       service_name, max_streams, stream_ttl_ns, storm_rate,
                       capture_thread.to_string(), decode_thread.to_string(), aliases.size(),
                       resources.to_string(), state.to_string());
}

void to_json(nlohmann::json& j, const VideoViewConfig& config) {
    j = nlohmann::json{{"service_name", config.service_name},
                       {"resources", config.resources},
                       {"max_streams", config.max_streams},
                       {"stream_ttl_ns", config.stream_ttl_ns},
                       {"storm_rate", config.storm_rate},
                       {"capture_thread", config.capture_thread},
                       {"decode_thread", config.decode_thread},
                       {"aliases", config.aliases},
                       {"state", config.state}};
}

void from_json(const nlohmann::json& j, VideoViewConfig& config) noexcept {
    if (!j.is_object()) {
        return;
    }
    read_string_field(j, "service_name", config.service_name);
    read_uint_field(j, "max_streams", config.max_streams);
    read_uint_field(j, "stream_ttl_ns", config.stream_ttl_ns);
    read_uint_field(j, "storm_rate", config.storm_rate);
    read_object_field(j, "capture_thread", config.capture_thread);
    read_object_field(j, "decode_thread", config.decode_thread);
    read_object_field(j, "resources", config.resources);
    read_object_field(j, "state", config.state);
    read_aliases(j, config.aliases);
}

std::string default_config_path() {
    const std::string xdg = environment("XDG_CONFIG_HOME");
    if (!xdg.empty()) {
        return xdg + "/nexigen/videoview.json";
    }
    const std::string home = environment("HOME");
    if (!home.empty()) {
        return home + "/.config/nexigen/videoview.json";
    }
    return "videoview.json";
}

nexigen::core::Status load_config(const std::string& path, VideoViewConfig& config,
                                  bool& warning) noexcept {
    warning = false;
    std::ifstream input(path);
    if (!input) {
        return {};
    }
    const auto document = nlohmann::json::parse(input, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        warning = true;
        return std::unexpected(nexigen::core::ErrorCode::InvalidArgument);
    }
    from_json(document, config);
    return {};
}

nexigen::core::Status save_config(const std::string& path, const VideoViewConfig& config) noexcept {
    std::error_code error;
    const std::filesystem::path destination(path);
    if (destination.has_parent_path()) {
        std::filesystem::create_directories(destination.parent_path(), error);
        if (error) {
            return std::unexpected(nexigen::core::ErrorCode::SystemError);
        }
    }
    const std::filesystem::path temporary = destination.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) {
            return std::unexpected(nexigen::core::ErrorCode::SystemError);
        }
        output << nlohmann::json(config).dump(2) << '\n';
        if (!output) {
            return std::unexpected(nexigen::core::ErrorCode::SystemError);
        }
    }
    std::filesystem::rename(temporary, destination, error);
    if (error) {
        return std::unexpected(nexigen::core::ErrorCode::SystemError);
    }
    return {};
}

} // namespace nexigen::videoview
