// nexigen::sm — single run-scoped SM status snapshot publication.
#include <nexigen/sm/state_publication.hpp>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/core/json_field.hpp>

namespace nexigen::sm {

namespace {

[[nodiscard]] std::uint64_t monotonic_raw_now_ns() noexcept {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

[[nodiscard]] core::Result<std::string> derive_service_name(std::string_view requested_run_id,
                                                            std::string& run_scope_out) {
    std::string effective_run_id(requested_run_id);
    if (effective_run_id.empty()) {
        auto scope = com::run_scope_from_env_if_present();
        if (!scope.has_value()) {
            return std::unexpected(core::ErrorCode::InvalidArgument);
        }
        if (scope->has_value()) {
            effective_run_id = std::string((*scope)->run_id_view());
        }
    }
    if (effective_run_id.empty()) {
        run_scope_out.clear();
        return std::string{"Nexigen/SM/Status"};
    }
    auto scope = com::RunScope::create(effective_run_id);
    if (!scope.has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    auto service = scope->channel("SM/Status");
    if (!service.has_value()) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    run_scope_out = scope->prefix;
    return *service;
}

[[nodiscard]] contracts::SmStatusSnapshot
seed_snapshot(const SmManifest& manifest, core::AppId owner, std::size_t& group_count) {
    contracts::SmStatusSnapshot snapshot{};
    snapshot.version = contracts::kSmStatusVersion;
    snapshot.owner = owner;
    snapshot.heartbeat_seq = 1U;
    const std::uint64_t now = monotonic_raw_now_ns();
    snapshot.mono_ns = now;
    group_count = std::min(manifest.function_groups.size(), contracts::kSmStatusMaxGroups);
    snapshot.group_count = static_cast<std::uint16_t>(group_count);
    for (std::size_t i = 0; i < group_count; ++i) {
        const FunctionGroup& group = manifest.function_groups[i];
        snapshot.groups[i].set_name(group.name);
        if (!group.states.empty()) {
            snapshot.groups[i].set_state(group.states.front());
        }
        snapshot.groups[i].last_change_mono_ns = now;
    }
    return snapshot;
}

} // namespace

com::Result<StatePublication> StatePublication::create(com::Node& node, const SmManifest& manifest,
                                                       std::string_view run_id,
                                                       core::AppId owner) noexcept {
    for (const FunctionGroup& group : manifest.function_groups) {
        if (group.name.size() > nexigen::contracts::kSmStatusNameBytes) {
            return std::unexpected(com::Error::InvalidArgument);
        }
    }
    std::string run_scope;
    auto service = derive_service_name(run_id, run_scope);
    if (!service) {
        return std::unexpected(com::Error::InvalidArgument);
    }
    const auto service_name = com::ServiceName::create(service->c_str());
    if (!service_name) {
        return std::unexpected(service_name.error());
    }
    StatePublication publication;
    publication.group_count_ = 0;
    publication.snapshot_ = seed_snapshot(manifest, owner, publication.group_count_);
    auto field =
        com::Field<contracts::SmStatusSnapshot>::create(node, *service_name, publication.snapshot_);
    if (!field) {
        return std::unexpected(field.error());
    }
    publication.status_field_.emplace(std::move(*field));
    publication.run_scope_ = std::move(run_scope);
    publication.service_name_ = std::move(*service);
    publication.last_publish_mono_ns_ = publication.snapshot_.mono_ns;
    return publication;
}

com::Result<StatePublication> StatePublication::create(com::Node& node, const SmManifest& manifest,
                                                       std::string_view run_id,
                                                       std::string_view owner_id) noexcept {
    auto owner = core::AppId::create(owner_id);
    if (!owner) {
        return std::unexpected(com::Error::InvalidArgument);
    }
    return create(node, manifest, run_id, *owner);
}

com::Status StatePublication::publish(std::size_t index, std::string_view state) noexcept {
    if (!status_field_.has_value()) {
        return std::unexpected(com::Error::InvalidState);
    }
    if (index >= group_count_ || index >= contracts::kSmStatusMaxGroups) {
        return std::unexpected(com::Error::InvalidArgument);
    }
    const std::uint64_t now = monotonic_raw_now_ns();
    snapshot_.groups[index].set_state(state);
    snapshot_.groups[index].last_change_mono_ns = now;
    snapshot_.mono_ns = now;
    ++snapshot_.heartbeat_seq;
    last_publish_mono_ns_ = now;
    const com::Status status = status_field_->set(snapshot_);
    if (!status) {
        ++publish_failures_;
        std::fprintf(stderr, "nexigen-sm: event=sm_status_degraded service=%s\n",
                     service_name_.c_str());
    }
    return status;
}

com::Status StatePublication::heartbeat(std::uint64_t now_mono_ns) noexcept {
    if (!status_field_.has_value()) {
        return std::unexpected(com::Error::InvalidState);
    }
    const std::uint64_t now = now_mono_ns == 0U ? monotonic_raw_now_ns() : now_mono_ns;
    snapshot_.mono_ns = now;
    ++snapshot_.heartbeat_seq;
    last_publish_mono_ns_ = now;
    const com::Status status = status_field_->set(snapshot_);
    if (!status) {
        ++publish_failures_;
        std::fprintf(stderr, "nexigen-sm: event=sm_status_degraded service=%s\n",
                     service_name_.c_str());
    }
    return status;
}

com::Status StatePublication::maybe_heartbeat(std::uint64_t now_mono_ns) noexcept {
    if (!status_field_.has_value()) {
        return std::unexpected(com::Error::InvalidState);
    }
    const std::uint64_t now = now_mono_ns == 0U ? monotonic_raw_now_ns() : now_mono_ns;
    if (last_publish_mono_ns_ != 0U && now >= last_publish_mono_ns_ &&
        now - last_publish_mono_ns_ < 1'000'000'000ULL) {
        return {};
    }
    return heartbeat(now);
}

std::string StatePublication::to_string() const {
    return std::format("StatePublication(groups={}, service={}, failures={}, snapshot={})",
                       group_count_, service_name_, publish_failures_, snapshot_.to_string());
}

void to_json(nlohmann::json& j, const StatePublication& publication) {
    nexigen::contracts::to_json(j, publication.snapshot_);
    j["service"] = publication.service_name_;
    j["run_scope"] = publication.run_scope_;
    j["publish_failures"] = publication.publish_failures_;
}

void from_json(const nlohmann::json& j, StatePublication& publication) noexcept {
    if (!j.is_object()) {
        return;
    }
    contracts::SmStatusSnapshot parsed = publication.snapshot_;
    nexigen::contracts::from_json(j, parsed);
    std::string service = publication.service_name_;
    std::string run_scope = publication.run_scope_;
    std::uint64_t failures = publication.publish_failures_;
    if (!core::json_field::read_optional_string(j, "service", service) ||
        !core::json_field::read_optional_string(j, "run_scope", run_scope) ||
        !core::json_field::read_optional_unsigned(j, "publish_failures", failures)) {
        return;
    }
    publication.snapshot_ = parsed;
    publication.service_name_ = std::move(service);
    publication.run_scope_ = std::move(run_scope);
    publication.publish_failures_ = failures;
}

} // namespace nexigen::sm
