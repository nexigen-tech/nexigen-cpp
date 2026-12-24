// nexigen::contracts — bounded generic metric labels (cold-path bodies).
#include <nexigen/contracts/metric_labels.hpp>

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace nexigen::contracts {

namespace {

[[nodiscard]] bool valid_key_identifier(std::string_view key) noexcept {
    if (key.empty() || key.size() > max_metric_label_key_length) {
        return false;
    }
    const auto is_alpha = [](char c) noexcept {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    };
    const auto is_alnum = [is_alpha](char c) noexcept {
        return is_alpha(c) || (c >= '0' && c <= '9');
    };
    if (!is_alpha(key.front())) {
        return false;
    }
    for (std::size_t i = 1U; i < key.size(); ++i) {
        if (!is_alnum(key[i])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool valid_label_pair(std::string_view key, std::string_view value) noexcept {
    if (!valid_key_identifier(key) || is_reserved_metric_label_key(key)) {
        return false;
    }
    return !value.empty() && value.size() <= max_metric_label_value_length;
}

[[nodiscard]] std::string_view field_view(const char* data, std::size_t capacity) noexcept {
    std::size_t length = 0U;
    while (length < capacity && data[length] != '\0') {
        ++length;
    }
    return std::string_view(data, length);
}

} // namespace

bool is_reserved_metric_label_key(std::string_view key) noexcept {
    for (const std::string_view reserved : reserved_metric_label_keys) {
        if (reserved == key) {
            return true;
        }
    }
    return false;
}

std::string_view MetricLabels::key(std::size_t index) const noexcept {
    if (index >= count || index >= max_metric_labels) {
        return {};
    }
    return field_view(keys[index], metric_label_key_capacity);
}

std::string_view MetricLabels::value(std::size_t index) const noexcept {
    if (index >= count || index >= max_metric_labels) {
        return {};
    }
    return field_view(values[index], metric_label_value_capacity);
}

core::Status MetricLabels::validate() const noexcept {
    if (count > max_metric_labels) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::string_view previous{};
    for (std::size_t i = 0U; i < count; ++i) {
        const std::string_view key_view = field_view(keys[i], metric_label_key_capacity);
        const std::string_view value_view = field_view(values[i], metric_label_value_capacity);
        if (key_view.empty() || key_view.size() > max_metric_label_key_length ||
            value_view.empty() || value_view.size() > max_metric_label_value_length) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (!valid_label_pair(key_view, value_view)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (i > 0U && !(previous < key_view)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        previous = key_view;
    }
    return {};
}

core::Status MetricLabels::build(std::span<const Entry> entries, MetricLabels& out) noexcept {
    if (entries.size() > max_metric_labels) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    std::array<Entry, max_metric_labels> sorted{};
    for (std::size_t i = 0U; i < entries.size(); ++i) {
        if (!valid_label_pair(entries[i].key, entries[i].value)) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        sorted[i] = entries[i];
    }
    // Insertion sort over the tiny bounded entry set: cold path, no allocation.
    for (std::size_t i = 1U; i < entries.size(); ++i) {
        const Entry current = sorted[i];
        std::size_t j = i;
        while (j > 0U && sorted[j - 1U].key > current.key) {
            sorted[j] = sorted[j - 1U];
            --j;
        }
        sorted[j] = current;
    }
    for (std::size_t i = 1U; i < entries.size(); ++i) {
        if (sorted[i - 1U].key == sorted[i].key) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
    }
    MetricLabels parsed{};
    parsed.count = static_cast<std::uint8_t>(entries.size());
    for (std::size_t i = 0U; i < entries.size(); ++i) {
        std::memcpy(parsed.keys[i], sorted[i].key.data(), sorted[i].key.size());
        parsed.keys[i][sorted[i].key.size()] = '\0';
        std::memcpy(parsed.values[i], sorted[i].value.data(), sorted[i].value.size());
        parsed.values[i][sorted[i].value.size()] = '\0';
    }
    out = parsed;
    return {};
}

bool MetricLabels::operator==(const MetricLabels& other) const noexcept {
    if (count != other.count) {
        return false;
    }
    for (std::size_t i = 0U; i < count && i < max_metric_labels; ++i) {
        if (key(i) != other.key(i) || value(i) != other.value(i)) {
            return false;
        }
    }
    return true;
}

std::string MetricLabels::to_string() const {
    std::string out = "MetricLabels(count=" + std::to_string(count);
    for (std::size_t i = 0U; i < count && i < max_metric_labels; ++i) {
        out += ", ";
        out += std::string(key(i));
        out += '=';
        out += std::string(value(i));
    }
    out += ')';
    return out;
}

std::string to_string(const MetricLabels& labels) {
    return labels.to_string();
}

void to_json(nlohmann::json& j, const MetricLabels& labels) {
    nlohmann::json entries = nlohmann::json::array();
    for (std::size_t i = 0U; i < labels.count && i < max_metric_labels; ++i) {
        entries.push_back(nlohmann::json{
            {"key", std::string(labels.key(i))},
            {"value", std::string(labels.value(i))},
        });
    }
    j = std::move(entries);
}

void from_json(const nlohmann::json& j, MetricLabels& out) noexcept {
    if (!j.is_array()) {
        return;
    }
    if (j.size() > max_metric_labels) {
        return;
    }
    std::array<MetricLabels::Entry, max_metric_labels> entries{};
    std::size_t count = 0U;
    for (const auto& item : j) {
        if (!item.is_object() || count >= max_metric_labels) {
            return;
        }
        const auto key_it = item.find("key");
        const auto value_it = item.find("value");
        if (key_it == item.end() || !key_it->is_string() || value_it == item.end() ||
            !value_it->is_string()) {
            return;
        }
        const auto& key_text = key_it->get_ref<const nlohmann::json::string_t&>();
        const auto& value_text = value_it->get_ref<const nlohmann::json::string_t&>();
        entries[count++] = MetricLabels::Entry{key_text, value_text};
    }
    MetricLabels parsed{};
    const core::Status built =
        MetricLabels::build(std::span<const MetricLabels::Entry>(entries.data(), count), parsed);
    if (built) {
        out = parsed;
    }
}

} // namespace nexigen::contracts
