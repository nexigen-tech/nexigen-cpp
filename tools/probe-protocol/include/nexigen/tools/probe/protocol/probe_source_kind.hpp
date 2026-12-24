// nexigen::tools::probe::protocol — ProbeSourceKind vocabulary.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/enum_traits.hpp>
#include <nexigen/core/serialization_mandate.hpp>

namespace nexigen::tools::probe::protocol {

/// @brief ProbeSourceKind shared protocol vocabulary.
enum class ProbeSourceKind : std::uint8_t {
    Pmu,     ///< PMU hardware counters.
    Resctrl, ///< resctrl filesystem.
    Ebpf,    ///< bounded eBPF accounting.
    Nvme,    ///< NVMe SMART/admin.
    Gpu,     ///< GPU read-only attributes.
};

/// @brief Canonical name of a ProbeSourceKind enumerator.
/// @param value Enumerator to render.
/// @return Static-storage name, or `"Unknown"` outside the table.
[[nodiscard]] constexpr std::string_view to_string(ProbeSourceKind value) noexcept {
    return core::enum_name(value);
}

/// @brief Parse a canonical ProbeSourceKind name.
/// @param name Candidate spelling.
/// @param out Destination, untouched on failure.
/// @return `true` on an exact match.
[[nodiscard]] constexpr bool from_string(std::string_view name, ProbeSourceKind& out) noexcept {
    return core::enum_value(name, out);
}

/// @brief ADL JSON writer emitting the canonical string.
/// @param j Destination JSON value.
/// @param value Enumerator to serialize.
void to_json(nlohmann::json& j, ProbeSourceKind value);

/// @brief ADL JSON reader, non-throwing and leave-on-failure.
/// @param j Source JSON value.
/// @param value Destination, unchanged for hostile input.
void from_json(const nlohmann::json& j, ProbeSourceKind& value) noexcept;

} // namespace nexigen::tools::probe::protocol

namespace nexigen::core {

/// @brief Vocabulary table for `nexigen::tools::probe::protocol::ProbeSourceKind`.
template <> struct EnumTraits<nexigen::tools::probe::protocol::ProbeSourceKind> {
    /// @brief One table row: enumerator and canonical name.
    struct Entry {
        nexigen::tools::probe::protocol::ProbeSourceKind value; ///< Enumerator.
        std::string_view name;                                  ///< Canonical spelling.
    };
    /// @brief Name table covering every enumerator.
    static constexpr std::array<Entry, 5> entries{{
        {nexigen::tools::probe::protocol::ProbeSourceKind::Pmu, "Pmu"},
        {nexigen::tools::probe::protocol::ProbeSourceKind::Resctrl, "Resctrl"},
        {nexigen::tools::probe::protocol::ProbeSourceKind::Ebpf, "Ebpf"},
        {nexigen::tools::probe::protocol::ProbeSourceKind::Nvme, "Nvme"},
        {nexigen::tools::probe::protocol::ProbeSourceKind::Gpu, "Gpu"},
    }};
    /// @brief Fallback name for unknown values.
    static constexpr std::string_view fallback = "Unknown";
};

} // namespace nexigen::core
