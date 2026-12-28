#include <nlohmann/json.hpp>

#include <nexigen/canopen/pdo_config.hpp>

#include <utility>

#include <nexigen/core/json_field.hpp>

namespace nexigen::canopen {

namespace {

nlohmann::json mapping_to_json(const EdsPdoMapping& mapping) {
    nlohmann::json entries = nlohmann::json::array();
    for (std::uint8_t index = 0U; index < mapping.count && index < mapping.entries.size();
         ++index) {
        entries.push_back(nlohmann::json{{"index", mapping.entries[index].index},
                                         {"subindex", mapping.entries[index].subindex},
                                         {"bits", mapping.entries[index].bits}});
    }
    return nlohmann::json{{"mapping_index", mapping.mapping_index},
                          {"pdo", mapping.pdo},
                          {"transmit", mapping.transmit},
                          {"count", mapping.count},
                          {"entries", std::move(entries)}};
}

void mapping_from_json(const nlohmann::json& node, EdsPdoMapping& mapping) noexcept {
    if (!node.is_object()) {
        return;
    }
    static_cast<void>(
        core::json_field::read_unsigned(node, "mapping_index", mapping.mapping_index));
    static_cast<void>(core::json_field::read_unsigned(node, "pdo", mapping.pdo));
    static_cast<void>(core::json_field::read_bool(node, "transmit", mapping.transmit));
    static_cast<void>(core::json_field::read_unsigned(node, "count", mapping.count));
    const auto entries = node.find("entries");
    if (entries != node.end() && entries->is_array()) {
        std::size_t index = 0U;
        for (const auto& entry : *entries) {
            if (index >= mapping.entries.size()) {
                break;
            }
            static_cast<void>(
                core::json_field::read_unsigned(entry, "index", mapping.entries[index].index));
            static_cast<void>(core::json_field::read_unsigned(entry, "subindex",
                                                              mapping.entries[index].subindex));
            static_cast<void>(
                core::json_field::read_unsigned(entry, "bits", mapping.entries[index].bits));
            ++index;
        }
    }
    if (mapping.count > mapping.entries.size()) {
        mapping.count = static_cast<std::uint8_t>(mapping.entries.size());
    }
}

template <std::size_t N>
nlohmann::json cob_array_to_json(const std::array<std::uint32_t, N>& values) {
    nlohmann::json out = nlohmann::json::array();
    for (const std::uint32_t value : values) {
        out.push_back(value);
    }
    return out;
}

template <std::size_t N>
void cob_array_from_json(const nlohmann::json& j, const char* key,
                         std::array<std::uint32_t, N>& values) noexcept {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array()) {
        return;
    }
    std::size_t index = 0U;
    for (const auto& value : *it) {
        if (index >= N) {
            break;
        }
        if (value.is_number_unsigned()) {
            values[index++] = value.get<unsigned>();
        }
    }
}

} // namespace

void to_json(nlohmann::json& j, const PdoConfig& config) {
    nlohmann::json tpdo = nlohmann::json::array();
    for (const EdsPdoMapping& mapping : config.tpdo) {
        tpdo.push_back(mapping_to_json(mapping));
    }
    nlohmann::json rpdo = nlohmann::json::array();
    for (const EdsPdoMapping& mapping : config.rpdo) {
        rpdo.push_back(mapping_to_json(mapping));
    }
    j = nlohmann::json{{"epoch", config.epoch},
                       {"valid", config.valid},
                       {"tpdo", std::move(tpdo)},
                       {"rpdo", std::move(rpdo)},
                       {"tpdo_cob", cob_array_to_json(config.tpdo_cob)},
                       {"rpdo_cob", cob_array_to_json(config.rpdo_cob)}};
}

void from_json(const nlohmann::json& j, PdoConfig& config) noexcept {
    if (!j.is_object()) {
        return;
    }
    static_cast<void>(core::json_field::read_unsigned(j, "epoch", config.epoch));
    static_cast<void>(core::json_field::read_bool(j, "valid", config.valid));
    const auto tpdo = j.find("tpdo");
    if (tpdo != j.end() && tpdo->is_array()) {
        std::size_t index = 0U;
        for (const auto& mapping : *tpdo) {
            if (index >= config.tpdo.size()) {
                break;
            }
            mapping_from_json(mapping, config.tpdo[index++]);
        }
    }
    const auto rpdo = j.find("rpdo");
    if (rpdo != j.end() && rpdo->is_array()) {
        std::size_t index = 0U;
        for (const auto& mapping : *rpdo) {
            if (index >= config.rpdo.size()) {
                break;
            }
            mapping_from_json(mapping, config.rpdo[index++]);
        }
    }
    cob_array_from_json(j, "tpdo_cob", config.tpdo_cob);
    cob_array_from_json(j, "rpdo_cob", config.rpdo_cob);
}

} // namespace nexigen::canopen
