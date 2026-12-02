#include <nexigen/canopen/pdo_config_tracker.hpp>

#include <cstring>

#include <nexigen/canopen/eds_cob_id_entry.hpp>
#include <nexigen/canopen/eds_mapping_entry.hpp>

namespace nexigen::canopen {

namespace {

std::uint32_t read_le32(const std::uint8_t* data) noexcept {
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8U) |
           (static_cast<std::uint32_t>(data[2]) << 16U) |
           (static_cast<std::uint32_t>(data[3]) << 24U);
}

} // namespace

std::uint32_t PdoConfigTracker::default_cob(bool transmit, std::uint8_t pdo,
                                            std::uint8_t node_id) noexcept {
    const std::uint32_t base = transmit ? 0x180U : 0x200U;
    return base + (static_cast<std::uint32_t>(pdo) - 1U) * 0x100U + node_id;
}

void PdoConfigTracker::reset() noexcept {
    config_ = {};
    dictionary_ = nullptr;
    node_id_ = 0U;
    dictionary_hash_ = 0U;
    initialized_ = false;
}

void PdoConfigTracker::set_mapping(PdoConfig& config, bool transmit, std::uint8_t pdo,
                                   std::uint8_t subindex, std::uint32_t value) noexcept {
    if (pdo == 0U || pdo > PdoConfig::pdos_per_direction || subindex == 0U || subindex > 8U) {
        return;
    }
    EdsPdoMapping& mapping =
        transmit ? config.tpdo[pdo - 1U] : config.rpdo[pdo - 1U];
    mapping.transmit = transmit;
    mapping.pdo = pdo;
    EdsMappingEntry entry{};
    entry.index = static_cast<std::uint16_t>((value >> 16U) & 0xFFFFU);
    entry.subindex = static_cast<std::uint8_t>((value >> 8U) & 0xFFU);
    entry.bits = static_cast<std::uint8_t>(value & 0xFFU);
    mapping.entries[subindex - 1U] = entry;
    if (subindex > mapping.count) {
        mapping.count = subindex;
    }
}

void PdoConfigTracker::build_defaults() noexcept {
    PdoConfig config{};
    config.valid = true;
    config.epoch = 0U;
    for (std::uint8_t pdo = 1U; pdo <= PdoConfig::pdos_per_direction; ++pdo) {
        config.tpdo[pdo - 1U].pdo = pdo;
        config.tpdo[pdo - 1U].transmit = true;
        config.rpdo[pdo - 1U].pdo = pdo;
        config.rpdo[pdo - 1U].transmit = false;
        config.tpdo_cob[pdo - 1U] = default_cob(true, pdo, node_id_);
        config.rpdo_cob[pdo - 1U] = default_cob(false, pdo, node_id_);
    }
    if (dictionary_ != nullptr) {
        for (const EdsPdoMapping& mapping : dictionary_->mappings()) {
            if (mapping.pdo == 0U || mapping.pdo > PdoConfig::pdos_per_direction) {
                continue;
            }
            if (mapping.transmit) {
                config.tpdo[mapping.pdo - 1U] = mapping;
            } else {
                config.rpdo[mapping.pdo - 1U] = mapping;
            }
        }
        for (const EdsCobIdEntry& entry : dictionary_->cob_ids()) {
            if (entry.pdo == 0U || entry.pdo > PdoConfig::pdos_per_direction) {
                continue;
            }
            if (entry.disabled) {
                if (entry.transmit) {
                    config.tpdo_cob[entry.pdo - 1U] = 0U;
                } else {
                    config.rpdo_cob[entry.pdo - 1U] = 0U;
                }
                continue;
            }
            const std::uint32_t resolved = entry.cob_id.resolve(node_id_);
            if (resolved > 0x7FFU) {
                continue;
            }
            if (entry.transmit) {
                config.tpdo_cob[entry.pdo - 1U] = resolved;
            } else {
                config.rpdo_cob[entry.pdo - 1U] = resolved;
            }
        }
    }
    config_ = config;
    initialized_ = true;
}

void PdoConfigTracker::init(const EdsDictionary& dictionary, std::uint8_t node_id) noexcept {
    reset();
    dictionary_ = &dictionary;
    node_id_ = node_id;
    dictionary_hash_ = dictionary.content_hash();
    build_defaults();
}

bool PdoConfigTracker::parse_cob_id(std::uint32_t value, std::uint32_t& resolved,
                                    bool& disabled) noexcept {
    disabled = (value & 0x80000000U) != 0U;
    resolved = value & 0x1FFFFFFFU;
    return disabled || resolved <= 0x7FFU;
}

PdoConfigWrite PdoConfigTracker::apply_mapping_write(std::uint16_t index, std::uint8_t subindex,
                                                     std::uint32_t value) noexcept {
    PdoConfigWrite out{};
    out.epoch = config_.epoch;
    const bool tpdo = index >= 0x1A00U && index <= 0x1BFFU;
    const bool rpdo = index >= 0x1600U && index <= 0x17FFU;
    if ((!tpdo && !rpdo) || subindex == 0U || subindex > 8U) {
        return out;
    }
    const std::uint8_t pdo =
        static_cast<std::uint8_t>((index - (tpdo ? 0x1A00U : 0x1600U)) + 1U);
    if (pdo > PdoConfig::pdos_per_direction) {
        return out;
    }
    PdoConfig next = config_;
    next.epoch = static_cast<std::uint8_t>(next.epoch + 1U);
    set_mapping(next, tpdo, pdo, subindex, value);
    config_ = next;
    out.changed = true;
    out.epoch = config_.epoch;
    return out;
}

PdoConfigWrite PdoConfigTracker::apply_cob_write(std::uint16_t index, std::uint8_t subindex,
                                                 std::uint32_t value) noexcept {
    PdoConfigWrite out{};
    out.epoch = config_.epoch;
    const bool tpdo = index >= 0x1800U && index <= 0x19FFU;
    const bool rpdo = index >= 0x1400U && index <= 0x15FFU;
    if ((!tpdo && !rpdo) || subindex != 1U) {
        return out;
    }
    const std::uint8_t pdo =
        static_cast<std::uint8_t>((index - (tpdo ? 0x1800U : 0x1400U)) + 1U);
    if (pdo > PdoConfig::pdos_per_direction) {
        return out;
    }
    std::uint32_t resolved = 0U;
    bool disabled = false;
    if (!parse_cob_id(value, resolved, disabled)) {
        return out;
    }
    PdoConfig next = config_;
    next.epoch = static_cast<std::uint8_t>(next.epoch + 1U);
    const std::uint32_t old_cob =
        tpdo ? next.tpdo_cob[pdo - 1U] : next.rpdo_cob[pdo - 1U];
    const std::uint32_t new_cob = disabled ? 0U : resolved;
    if (tpdo) {
        next.tpdo_cob[pdo - 1U] = new_cob;
    } else {
        next.rpdo_cob[pdo - 1U] = new_cob;
    }
    config_ = next;
    out.changed = true;
    out.cob_changed = true;
    out.transmit = tpdo;
    out.pdo = pdo;
    out.old_cob = old_cob;
    out.new_cob = new_cob;
    out.disabled = disabled;
    out.epoch = config_.epoch;
    return out;
}

PdoConfigWrite PdoConfigTracker::apply_write(std::uint16_t index, std::uint8_t subindex,
                                             const std::uint8_t* data,
                                             std::size_t size) noexcept {
    PdoConfigWrite out{};
    out.epoch = config_.epoch;
    if (!initialized_ || data == nullptr || size < 4U) {
        return out;
    }
    const std::uint32_t value = read_le32(data);
    if ((index >= 0x1A00U && index <= 0x1BFFU) || (index >= 0x1600U && index <= 0x17FFU)) {
        return apply_mapping_write(index, subindex, value);
    }
    if ((index >= 0x1800U && index <= 0x19FFU) || (index >= 0x1400U && index <= 0x15FFU)) {
        return apply_cob_write(index, subindex, value);
    }
    return out;
}

std::string PdoConfigTracker::to_string() const {
    return std::format("PdoConfigTracker(node={}, epoch={}, valid={})", node_id_,
                       config_.epoch, config_.valid);
}

} // namespace nexigen::canopen
