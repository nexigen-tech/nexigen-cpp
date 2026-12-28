// nexigen::app — compiled JSON support for ApplicationLifecycleReporter.
#include <nexigen/app/application_lifecycle_reporter.hpp>

#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <nexigen/core/json_field.hpp>

namespace nexigen::app {

namespace {

[[nodiscard]] bool read_reporter_text(const nlohmann::json& j, std::string& app,
                                      std::string& detail, std::string& service) noexcept {
    return core::json_field::read_string(j, "app", app) &&
           app.size() <= contracts::kApplicationLifecycleNameBytes &&
           core::json_field::read_string(j, "detail", detail) &&
           core::json_field::read_string(j, "service", service);
}

[[nodiscard]] bool read_reporter_numbers(const nlohmann::json& j, std::uint64_t& sequence,
                                         std::uint64_t& mono_ns, std::uint64_t& failures) noexcept {
    return core::json_field::read_unsigned(j, "sequence", sequence) &&
           core::json_field::read_unsigned(j, "mono_ns", mono_ns) &&
           core::json_field::read_unsigned(j, "publish_failures", failures);
}

[[nodiscard]] bool read_required_string(const nlohmann::json& j, const char* key,
                                        std::string& out) noexcept {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_string()) {
        return false;
    }
    const auto* const text = it->get_ptr<const nlohmann::json::string_t*>();
    if (text == nullptr) {
        return false;
    }
    out = *text;
    return true;
}

} // namespace

void to_json(nlohmann::json& j, const ApplicationLifecycleReporter& reporter) {
    j = nlohmann::json{{"app", reporter.app_name_},
                       {"app_id", reporter.app_id_},
                       {"phase", reporter.last_phase_},
                       {"sequence", reporter.sequence_},
                       {"mono_ns", reporter.last_mono_ns_},
                       {"detail", reporter.last_detail_},
                       {"publish_failures", reporter.publish_failures_},
                       {"service", reporter.service_name_}};
}

void from_json(const nlohmann::json& j, ApplicationLifecycleReporter& reporter) noexcept {
    if (!j.is_object()) {
        return;
    }
    std::string app = reporter.app_name_;
    std::string detail = reporter.last_detail_;
    std::string service = reporter.service_name_;
    std::string id_text;
    std::string phase_text;
    contracts::ApplicationPhase phase = reporter.last_phase_;
    std::uint64_t sequence = reporter.sequence_;
    std::uint64_t mono_ns = reporter.last_mono_ns_;
    std::uint64_t failures = reporter.publish_failures_;
    if (!read_reporter_text(j, app, detail, service) ||
        !read_reporter_numbers(j, sequence, mono_ns, failures) ||
        !read_required_string(j, "app_id", id_text) ||
        !read_required_string(j, "phase", phase_text)) {
        return;
    }
    auto parsed_id = core::AppId::create(std::string_view(id_text));
    if (!parsed_id || !from_string(std::string_view(phase_text), phase)) {
        return;
    }
    reporter.app_name_ = std::move(app);
    reporter.app_id_ = *parsed_id;
    reporter.service_name_ = std::move(service);
    reporter.last_phase_ = phase;
    reporter.sequence_ = sequence;
    reporter.last_mono_ns_ = mono_ns;
    reporter.last_detail_ = std::move(detail);
    reporter.publish_failures_ = failures;
}

} // namespace nexigen::app
