/// @file session_manifest.hpp
/// @brief Self-description of one recorded session (`session.json`).
///
/// The manifest mirrors the effective settings, schema/channel registry, and
/// every segment's state, and is replaced atomically after each change.
///
/// @note Spec `recorder/raw-storage`, requirements "Session manifest and segment
///       triplet", "Embedded schema and channel registry", and "Self-contained
///       session portability".
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/recorder/channel_declare.hpp>
#include <nexigen/recorder/recorder_types.hpp>
#include <nexigen/recorder/schema_declare.hpp>
#include <nexigen/recorder/storage_settings.hpp>
#include <nexigen/recorder/wire_types.hpp>

/// @file segment_info.hpp
/// @brief Manifest entry for one segment triplet.
///
/// @note Spec `recorder/raw-storage`, requirements "Session manifest and segment
///       triplet", "Rotation and retention", and "Crash recovery".

namespace nexigen::recorder {

/// @brief One `.nxrec`/`.nxidx`/`.nxvid` triplet as recorded in the manifest.
///
/// Paths are relative to the session directory; `closed` becomes true only after
/// a valid `SegmentFooter` is written. Retention removes whole closed entries.
///
/// @note Spec `recorder/raw-storage`, requirement "Session manifest and segment
///       triplet"; `start_commit_ns`/`end_commit_ns` use the writer's commit
///       clock, not the event time.
struct SegmentInfo {
    std::uint32_t seq{0};             ///< 0-based segment sequence
    std::string rec_path{};           ///< relative `.nxrec` path
    std::string idx_path{};           ///< relative `.nxidx` path
    std::string vid_path{};           ///< relative `.nxvid` path
    bool closed{false};               ///< clean footer written
    std::uint64_t records{0};         ///< records written
    std::uint64_t gaps{0};            ///< gap records written
    std::uint64_t rec_bytes{0};       ///< bytes in `.nxrec`
    std::uint64_t vid_bytes{0};       ///< bytes in `.nxvid`
    std::uint64_t start_commit_ns{0}; ///< first commit time
    std::uint64_t end_commit_ns{0};   ///< last commit time

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable segment summary.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper mirroring `SegmentInfo::to_string`.
/// @param segment Value to render.
/// @return Human-readable summary.
[[nodiscard]] inline std::string to_string(const SegmentInfo& segment) {
    return segment.to_string();
}

/// @brief Serialize a segment entry to `session.json`.
/// @param j Destination JSON object.
/// @param segment Segment entry to serialize.
void to_json(nlohmann::json& j, const SegmentInfo& segment);

/// @brief Parse a segment entry from `session.json`.
/// @param j Source JSON object.
/// @param segment Destination segment entry.
void from_json(const nlohmann::json& j, SegmentInfo& segment) noexcept;

} // namespace nexigen::recorder

namespace nexigen::recorder {

/// @brief The complete self-description of one recorded session.
///
/// A reader can list, inspect, and decode the session from this object plus the
/// embedded declarations; no external schema, SDK, or environment is required.
///
/// @note Spec `recorder/raw-storage`, requirement "Session manifest and segment
///       triplet"; `clean_close` is false until the final footer is written.
struct SessionManifest {
    RecorderFormat format{RecorderFormat::Raw};       ///< raw only in revision 1
    std::uint16_t version{kFormatVersion};            ///< format major version
    std::string session_id{};                         ///< safe session id
    TimeDomain time_domain{TimeDomain::MonotonicRaw}; ///< timestamp domain
    std::string boot_token{};                         ///< 16-hex kernel boot token
    std::string boot_uuid{};                          ///< full kernel boot UUID
    std::uint64_t time_base_epoch{0};                 ///< time-base epoch binding
    std::string run_id{};                             ///< run the session was recorded under
    StorageSettings settings{};                       ///< effective storage settings
    std::vector<SchemaDeclare> schemas{};             ///< full embedded schema table
    std::vector<ChannelDeclare> channels{};           ///< channel table
    std::vector<SegmentInfo> segments{};              ///< segment catalog
    bool clean_close{false};                          ///< final segment footer written

    /// @brief Validate the schema/channel tables and segment catalog.
    /// @return `Ok`, or `InvalidArgument`/`NotFound`/`Conflict`/`ResourceExhausted`.
    /// @note Cross-checks every channel's schema id and rejects duplicate ids
    ///       before any segment is opened.
    [[nodiscard]] core::Status validate() const noexcept;

    /// @brief Cold-path diagnostic rendering.
    /// @return Human-readable manifest summary.
    [[nodiscard]] std::string to_string() const;
};

/// @brief Free helper mirroring `SessionManifest::to_string`.
/// @param manifest Value to render.
/// @return Human-readable summary.
[[nodiscard]] inline std::string to_string(const SessionManifest& manifest) {
    return manifest.to_string();
}

/// @brief Serialize a session manifest to `session.json`.
/// @param j Destination JSON object.
/// @param manifest Manifest to serialize.
/// @note Spec `recorder/raw-storage`, requirement "Storage type serialization".
void to_json(nlohmann::json& j, const SessionManifest& manifest);

/// @brief Parse a session manifest from `session.json`.
/// @param j Source JSON object.
/// @param manifest Destination manifest.
void from_json(const nlohmann::json& j, SessionManifest& manifest) noexcept;

} // namespace nexigen::recorder
