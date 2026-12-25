// nexigen::observe — embedded static asset registry.
#pragma once

#include <cstddef>
#include <string_view>

namespace nexigen::observe {

/// @brief One embedded static asset with content hash and content type.
struct EmbeddedAsset {
    const char* path;          ///< URL path without leading slash (e.g. "index.html").
    const char* content_type;  ///< MIME content type.
    const unsigned char* data; ///< Embedded bytes.
    std::size_t size;          ///< Byte length.
    const char* sha256;        ///< Lowercase hex SHA-256 of the bytes.
};

/// @brief All embedded assets (sorted by path).
[[nodiscard]] const EmbeddedAsset* embedded_assets_begin() noexcept;
/// @brief One past the last embedded asset.
[[nodiscard]] const EmbeddedAsset* embedded_assets_end() noexcept;
/// @brief Find an asset by URL path (leading slash optional).
[[nodiscard]] const EmbeddedAsset* find_embedded_asset(std::string_view path) noexcept;
/// @brief Pinned vendored uPlot version.
[[nodiscard]] const char* embedded_uplot_version() noexcept;

} // namespace nexigen::observe
