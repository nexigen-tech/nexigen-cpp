#pragma once

#include <cstdint>
#include <string>

/// @namespace nexigen::tools::can
/// @brief Tool-only CAN command-line, binding and client helpers.
namespace nexigen::tools::can {

/// @brief One `--eds <channel>:<node>:<path>` monitor binding.
///
/// The value is parsed structurally here; the monitor resolves the channel name
/// and validates the node range before it opens the bus.
struct EdsBinding {
    std::string channel{}; ///< Logical channel name the tool knows.
    std::uint16_t node{0}; ///< CANopen node id; validated into 1..127 at startup.
    std::string path{};    ///< EDS/DCF file path.

    /// @brief Cold-path diagnostic rendering.
    /// @return Text with the channel, node and path.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper mirroring `EdsBinding::to_string`.
/// @param binding Binding to render.
/// @return One-line summary.
[[nodiscard]] inline std::string to_string(const EdsBinding& binding) {
    return binding.to_string();
}

} // namespace nexigen::tools::can
