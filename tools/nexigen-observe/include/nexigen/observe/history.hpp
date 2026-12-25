// nexigen::observe — read-through durable history and session helpers.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/core/result.hpp>

namespace nexigen::observe {

/// @brief One bounded read-through page from a durable source.
struct HistoryPage {
    std::vector<nlohmann::json> records{}; ///< Bounded decoded records.
    std::vector<nlohmann::json> gaps{};    ///< Explicit gaps/discarded records.
    std::uint64_t next_offset{0};          ///< Cursor for the next page.
    bool truncated{false};                 ///< More records may follow.
};

/// @brief Read bounded JSONL records from `path` starting at line `offset`.
[[nodiscard]] HistoryPage read_jsonl_page(const std::string& path, std::uint64_t offset,
                                          std::uint32_t limit);
/// @brief Tail a `.nxrec` session/session dir bounded through `recorder::SessionTail`.
[[nodiscard]] core::Result<HistoryPage> tail_session_page(const std::string& path,
                                                          std::uint32_t limit);
/// @brief Read offline session metadata/inventory through `recorder::SessionReader`.
[[nodiscard]] core::Result<HistoryPage> read_session_offline_page(const std::string& path,
                                                                  std::uint32_t limit);
/// @brief Bounded artifact reader for metricsd/logd JSONL files.
[[nodiscard]] HistoryPage read_artifact_page(const std::string& path, std::uint64_t offset,
                                             std::uint32_t limit);
/// @brief Bounded traced artifact inventory (names only; spans are Phase 2).
[[nodiscard]] HistoryPage read_traced_inventory(const std::string& directory, std::uint32_t limit);

/// @brief Read bounded records from a named durable artifact source (`metricsd`/`logd`).
[[nodiscard]] std::vector<nlohmann::json>
read_artifact_records(const std::string& base, std::string_view source, std::uint32_t limit);

/// @brief Read bounded durable log files for a run/session directory.
[[nodiscard]] std::vector<nlohmann::json> read_durable_logs(const std::string& base,
                                                            std::uint32_t limit);

} // namespace nexigen::observe
