// nexigen::observe — time-series, envelope, and host snapshot JSON units.
#include "nexigen/observe/host_snapshot.hpp"
#include "nexigen/observe/json_helpers.hpp"
#include "nexigen/observe/observe_envelope.hpp"
#include "nexigen/observe/time_series.hpp"

#include <string>
#include <vector>

namespace nexigen::observe {

namespace {

bool read_number_array(const nlohmann::json& j, std::string_view key,
                       std::vector<double>& out) noexcept {
    const auto found = j.find(std::string(key));
    if (found == j.end() || !found->is_array()) {
        return false;
    }
    std::vector<double> parsed;
    parsed.reserve(found->size());
    for (const auto& entry : *found) {
        if (!entry.is_number()) {
            return false;
        }
        parsed.push_back(entry.get<double>());
    }
    out = std::move(parsed);
    return true;
}

bool read_u64_array(const nlohmann::json& j, std::string_view key,
                    std::vector<std::uint64_t>& out) noexcept {
    const auto found = j.find(std::string(key));
    if (found == j.end() || !found->is_array()) {
        return false;
    }
    std::vector<std::uint64_t> parsed;
    parsed.reserve(found->size());
    for (const auto& entry : *found) {
        if (!entry.is_number_unsigned()) {
            return false;
        }
        parsed.push_back(entry.get<std::uint64_t>());
    }
    out = std::move(parsed);
    return true;
}

bool read_i64_array(const nlohmann::json& j, std::string_view key, bool nullable,
                    std::vector<std::int64_t>& out) noexcept {
    const auto found = j.find(std::string(key));
    if (found == j.end() || !found->is_array()) {
        return false;
    }
    std::vector<std::int64_t> parsed;
    parsed.reserve(found->size());
    for (const auto& entry : *found) {
        if (nullable && entry.is_null()) {
            parsed.push_back(kObserveUtcUnresolved);
        } else if (entry.is_number_integer()) {
            parsed.push_back(entry.get<std::int64_t>());
        } else {
            return false;
        }
    }
    out = std::move(parsed);
    return true;
}

bool shape_ok(const TimeSeries& series) noexcept {
    if (series.t_mono_ns.size() != series.t_utc_ns.size() ||
        series.t_mono_ns.size() != series.values.size()) {
        return false;
    }
    const std::size_t size = series.values.size();
    if (series.min_values.has_value() && series.min_values->size() != size) {
        return false;
    }
    if (series.max_values.has_value() && series.max_values->size() != size) {
        return false;
    }
    if (series.stddev_values.has_value() && series.stddev_values->size() != size) {
        return false;
    }
    if (series.count_values.has_value() && series.count_values->size() != size) {
        return false;
    }
    return true;
}

} // namespace

bool TimeSeries::aligned() const noexcept {
    return shape_ok(*this);
}

std::string TimeSeries::to_string() const {
    std::string out =
        "TimeSeries(samples=" + std::to_string(values.size()) +
        ", gaps=" + std::to_string(gaps.size()) + ", stats=" +
        ((min_values.has_value() || min_values.has_value() || max_values.has_value() ||
          stddev_values.has_value() || count_values.has_value())
             ? "true"
             : "false") +
        ")";
    return out;
}

void to_json(nlohmann::json& j, const TimeSeries& series) {
    nlohmann::json mono = nlohmann::json::array();
    nlohmann::json utc = nlohmann::json::array();
    nlohmann::json values = nlohmann::json::array();
    for (std::size_t i = 0; i < series.t_mono_ns.size(); ++i) {
        mono.push_back(series.t_mono_ns[i]);
        if (i < series.t_utc_ns.size() && series.t_utc_ns[i] != kObserveUtcUnresolved) {
            utc.push_back(series.t_utc_ns[i]);
        } else {
            utc.push_back(nullptr);
        }
        values.push_back(i < series.values.size() ? series.values[i] : 0.0);
    }
    nlohmann::json gaps = nlohmann::json::array();
    for (const SeriesGap& gap : series.gaps) {
        gaps.push_back(gap);
    }
    j = nlohmann::json{{"t_mono_ns", mono}, {"t_utc_ns", utc}, {"values", values}, {"gaps", gaps}};
    if (series.min_values.has_value()) {
        j["min_values"] = *series.min_values;
    }
    if (series.max_values.has_value()) {
        j["max_values"] = *series.max_values;
    }
    if (series.stddev_values.has_value()) {
        j["stddev_values"] = *series.stddev_values;
    }
    if (series.count_values.has_value()) {
        j["count_values"] = *series.count_values;
    }
}

bool read_optional_numbers(const nlohmann::json& j, std::string_view key,
                           std::optional<std::vector<double>>& out) noexcept {
    if (!j.contains(std::string(key))) {
        return true;
    }
    std::vector<double> values;
    if (!read_number_array(j, key, values)) {
        return false;
    }
    out = std::move(values);
    return true;
}

bool read_gaps(const nlohmann::json& j, std::vector<SeriesGap>& out) noexcept {
    const auto gaps_it = j.find("gaps");
    if (gaps_it == j.end()) {
        return true;
    }
    if (!gaps_it->is_array()) {
        return false;
    }
    for (const auto& entry : *gaps_it) {
        SeriesGap gap{};
        from_json(entry, gap);
        out.push_back(std::move(gap));
    }
    return true;
}

void from_json(const nlohmann::json& j, TimeSeries& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    TimeSeries staged{};
    if (!read_i64_array(j, "t_mono_ns", false, staged.t_mono_ns) ||
        !read_i64_array(j, "t_utc_ns", true, staged.t_utc_ns) ||
        !read_number_array(j, "values", staged.values) || !read_gaps(j, staged.gaps) ||
        !read_optional_numbers(j, "min_values", staged.min_values) ||
        !read_optional_numbers(j, "max_values", staged.max_values) ||
        !read_optional_numbers(j, "stddev_values", staged.stddev_values)) {
        return;
    }
    if (j.contains("count_values")) {
        std::vector<std::uint64_t> values;
        if (!read_u64_array(j, "count_values", values)) {
            return;
        }
        staged.count_values = std::move(values);
    }
    if (!shape_ok(staged)) {
        return;
    }
    out = std::move(staged);
}

std::string ObserveEnvelope::to_string() const {
    return "ObserveEnvelope(schema_version=" + schema_version +
           ", generated_mono_ns=" + std::to_string(generated_mono_ns) +
           ", time_base=" + time_base.to_string() + ", payload=" + payload.dump() + ")";
}

void to_json(nlohmann::json& j, const ObserveEnvelope& envelope) {
    j = envelope.payload.is_object() ? envelope.payload : nlohmann::json::object();
    if (!j.is_object()) {
        j = nlohmann::json::object();
    }
    j["schema_version"] = envelope.schema_version;
    j["generated_mono_ns"] = envelope.generated_mono_ns;
    j["time_base"] = envelope.time_base;
}

void from_json(const nlohmann::json& j, ObserveEnvelope& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    ObserveEnvelope staged = out;
    const std::string* version = json_string(j, "schema_version");
    const auto tb_it = j.find("time_base");
    if (version == nullptr || tb_it == j.end() || !tb_it->is_object() ||
        !json_u64(j, "generated_mono_ns", staged.generated_mono_ns)) {
        return;
    }
    staged.schema_version = *version;
    from_json(*tb_it, staged.time_base);
    staged.payload = nlohmann::json::object();
    for (const auto& [key, value] : j.items()) {
        if (key != "schema_version" && key != "generated_mono_ns" && key != "time_base") {
            staged.payload[key] = value;
        }
    }
    out = std::move(staged);
}

nlohmann::json make_envelope_json(std::uint64_t generated_mono_ns, const TimeBaseInfo& time_base,
                                  nlohmann::json payload) {
    ObserveEnvelope envelope{};
    envelope.generated_mono_ns = generated_mono_ns;
    envelope.time_base = time_base;
    envelope.payload = std::move(payload);
    nlohmann::json out;
    to_json(out, envelope);
    return out;
}

std::string HostSnapshot::to_string() const {
    return "HostSnapshot(generated_mono_ns=" + std::to_string(generated_mono_ns) +
           ", sources=" + std::to_string(sources.size()) +
           ", warnings=" + std::to_string(warnings.size()) + ", cpu=" + cpu.dump() +
           ", interrupts=" + interrupts.dump() + ", sensors=" + sensors.dump() +
           ", inventory=" + inventory.dump() + ")";
}

const HostSourceStatus* HostSnapshot::find_source(std::string_view id) const noexcept {
    for (const HostSourceStatus& source : sources) {
        if (source.id == id) {
            return &source;
        }
    }
    return nullptr;
}

void to_json(nlohmann::json& j, const HostSnapshot& snapshot) {
    j = nlohmann::json{{"generated_mono_ns", snapshot.generated_mono_ns},
                       {"sources", snapshot.sources},
                       {"warnings", snapshot.warnings},
                       {"cpu", snapshot.cpu},
                       {"interrupts", snapshot.interrupts},
                       {"sensors", snapshot.sensors},
                       {"inventory", snapshot.inventory}};
}

void from_json(const nlohmann::json& j, HostSnapshot& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    HostSnapshot staged = out;
    const auto sources_it = j.find("sources");
    const auto warnings_it = j.find("warnings");
    if (sources_it == j.end() || warnings_it == j.end() || !sources_it->is_array() ||
        !warnings_it->is_array()) {
        return;
    }
    staged.sources.clear();
    for (const auto& entry : *sources_it) {
        HostSourceStatus status{};
        from_json(entry, status);
        staged.sources.push_back(std::move(status));
    }
    staged.warnings.clear();
    for (const auto& entry : *warnings_it) {
        HostWarning warning{};
        from_json(entry, warning);
        staged.warnings.push_back(std::move(warning));
    }
    for (const std::string_view key : {"cpu", "interrupts", "sensors", "inventory"}) {
        const auto section = j.find(std::string(key));
        if (section == j.end() || !section->is_object()) {
            return;
        }
    }
    staged.cpu = *j.find("cpu");
    staged.interrupts = *j.find("interrupts");
    staged.sensors = *j.find("sensors");
    staged.inventory = *j.find("inventory");
    out = std::move(staged);
}

} // namespace nexigen::observe
