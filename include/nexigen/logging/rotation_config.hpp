// nexigen::logging — rotation policy configuration (spec logging/file-logger).
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <nexigen/core/result.hpp>
#include <nexigen/logging/rotation_schedule.hpp>

namespace nexigen::logging {

namespace detail {
struct LoggingSettingsStaging;
} // namespace detail

/// @brief Declarative rotation policy copied into `ValidatedFileLoggerConfig` at construction.
///
/// Immutable cold-path value: private storage, read-only accessors, a nested
/// `Builder` and a strict static `from_json` factory. The writer derives every
/// boundary from it, so no producer thread reads the policy.
///
/// @note Spec `logging/file-logger`, requirement "Hitch-free scheduled directory rotation".
class RotationConfig {
public:
    /// @brief Fluent staged construction of an immutable rotation policy.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const RotationConfig& seed) noexcept;

        Builder& set_kind(RotationSchedule value) noexcept;
        Builder& set_custom_ns(std::uint64_t value) noexcept;
        [[nodiscard]] core::Result<RotationConfig>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        RotationSchedule kind_{RotationSchedule::Hourly};
        std::uint64_t custom_ns_{0};

        friend class RotationConfig;
    };

    RotationConfig() noexcept = default;
    RotationConfig(const RotationConfig&) = default;
    RotationConfig& operator=(const RotationConfig&) = default;
    RotationConfig(RotationConfig&&) noexcept = default;
    RotationConfig& operator=(RotationConfig&&) noexcept = default;

    /// @brief Parse and validate a rotation policy document (cold path).
    [[nodiscard]] static core::Result<RotationConfig>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Schedule selector; the `Custom` enumerator makes `custom_ns` authoritative.
    [[nodiscard]] RotationSchedule kind() const noexcept { return kind_; }
    /// @brief Custom epoch-anchored window length in nanoseconds.
    [[nodiscard]] std::uint64_t custom_ns() const noexcept { return custom_ns_; }

    /// @brief Cold-path diagnostic rendering of the schedule and custom period.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with `kind_` replaced (immutable update helper).
    [[nodiscard]] RotationConfig with_kind(RotationSchedule value) const noexcept {
        RotationConfig out = *this;
        out.kind_ = value;
        return out;
    }
    /// @brief Return a copy with `custom_ns_` replaced (immutable update helper).
    [[nodiscard]] RotationConfig with_custom_ns(std::uint64_t value) const noexcept {
        RotationConfig out = *this;
        out.custom_ns_ = value;
        return out;
    }

private:
    RotationSchedule kind_{RotationSchedule::Hourly};
    std::uint64_t custom_ns_{0};

    friend class Builder;
    friend struct detail::LoggingSettingsStaging;
};

/// @brief Free `to_string` entry point for the rotation policy (mandate 9).
[[nodiscard]] inline std::string to_string(const RotationConfig& cfg) {
    return cfg.to_string();
}

/// @brief Grouped file-logger rotation, size and retention policy.
///
/// Immutable cold-path value composed by `ValidatedFileLoggerConfig::file()`.
///
/// @note Spec `logging/file-logger`, requirement
///       "FileLogPolicy groups rotation and retention".
class FileLogPolicy {
public:
    /// @brief Fluent staged construction of an immutable file log policy.
    class Builder {
    public:
        Builder() = default;
        explicit Builder(const FileLogPolicy& seed) noexcept;

        Builder& set_rotation(RotationConfig value) noexcept;
        Builder& set_max_file_size_bytes(std::uint64_t value) noexcept;
        Builder& set_max_files(std::uint32_t value) noexcept;
        Builder& set_max_total_bytes(std::uint64_t value) noexcept;
        [[nodiscard]] core::Result<FileLogPolicy>
        build(std::string_view* failure_field = nullptr) const noexcept;

    private:
        RotationConfig rotation_{};
        std::uint64_t max_file_size_bytes_{104857600ULL};
        std::uint32_t max_files_{0U};
        std::uint64_t max_total_bytes_{0ULL};

        friend class FileLogPolicy;
    };

    FileLogPolicy() noexcept = default;
    FileLogPolicy(const FileLogPolicy&) = default;
    FileLogPolicy& operator=(const FileLogPolicy&) = default;
    FileLogPolicy(FileLogPolicy&&) noexcept = default;
    FileLogPolicy& operator=(FileLogPolicy&&) noexcept = default;

    /// @brief Parse and validate a file log policy document (cold path).
    [[nodiscard]] static core::Result<FileLogPolicy>
    from_json(const nlohmann::json& j, std::string_view* failure_field = nullptr) noexcept;

    /// @brief Scheduled rotation policy; `None` keeps a single fixed directory.
    [[nodiscard]] const RotationConfig& rotation() const noexcept { return rotation_; }
    /// @brief Size-based rotation threshold in bytes; `0` disables segment rotation.
    [[nodiscard]] std::uint64_t max_file_size_bytes() const noexcept {
        return max_file_size_bytes_;
    }
    /// @brief Maximum retained matching files including the active file; `0` disables.
    [[nodiscard]] std::uint32_t max_files() const noexcept { return max_files_; }
    /// @brief Maximum retained matching bytes including the active file; `0` disables.
    [[nodiscard]] std::uint64_t max_total_bytes() const noexcept { return max_total_bytes_; }

    /// @brief Cold-path diagnostic rendering of every file policy field.
    [[nodiscard]] std::string to_string() const;

    /// @brief Return a copy with the rotation policy replaced.
    [[nodiscard]] FileLogPolicy with_rotation(RotationConfig value) const noexcept {
        FileLogPolicy out = *this;
        out.rotation_ = value;
        return out;
    }
    /// @brief Return a copy with `max_file_size_bytes_` replaced (immutable update helper).
    [[nodiscard]] FileLogPolicy with_max_file_size_bytes(std::uint64_t value) const noexcept {
        FileLogPolicy out = *this;
        out.max_file_size_bytes_ = value;
        return out;
    }
    /// @brief Return a copy with `max_files_` replaced (immutable update helper).
    [[nodiscard]] FileLogPolicy with_max_files(std::uint32_t value) const noexcept {
        FileLogPolicy out = *this;
        out.max_files_ = value;
        return out;
    }
    /// @brief Return a copy with `max_total_bytes_` replaced (immutable update helper).
    [[nodiscard]] FileLogPolicy with_max_total_bytes(std::uint64_t value) const noexcept {
        FileLogPolicy out = *this;
        out.max_total_bytes_ = value;
        return out;
    }

private:
    RotationConfig rotation_{};
    std::uint64_t max_file_size_bytes_{104857600ULL};
    std::uint32_t max_files_{0U};
    std::uint64_t max_total_bytes_{0ULL};

    friend class Builder;
    friend struct detail::LoggingSettingsStaging;
};

/// @brief Free `to_string` entry point for the file log policy (mandate 9).
[[nodiscard]] inline std::string to_string(const FileLogPolicy& cfg) {
    return cfg.to_string();
}

/// @brief ADL JSON writer for the file log policy.
void to_json(nlohmann::json& j, const FileLogPolicy& cfg);

/// @brief ADL JSON writer for the rotation policy.
void to_json(nlohmann::json& j, const RotationConfig& cfg);

} // namespace nexigen::logging
