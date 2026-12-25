// nexigen::observe — model enum and simple value-type conversions.
#include "nexigen/observe/api_error.hpp"
#include "nexigen/observe/gap_reason.hpp"
#include "nexigen/observe/host_source_status.hpp"
#include "nexigen/observe/host_warning.hpp"
#include "nexigen/observe/host_warning_kind.hpp"
#include "nexigen/observe/json_helpers.hpp"
#include "nexigen/observe/live_ring_config.hpp"
#include "nexigen/observe/liveness_assessment.hpp"
#include "nexigen/observe/liveness_state.hpp"
#include "nexigen/observe/observe_degradation.hpp"
#include "nexigen/observe/observe_log_record.hpp"
#include "nexigen/observe/observe_run_mode.hpp"
#include "nexigen/observe/series_gap.hpp"
#include "nexigen/observe/source_summary.hpp"
#include "nexigen/observe/sse_event_type.hpp"
#include "nexigen/observe/time_base_info.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace nexigen::observe {

namespace {

std::string join_degradations(const std::vector<ObserveDegradation>& values) {
    std::string out;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i != 0U) {
            out += ",";
        }
        out += to_string(values[i]);
    }
    return out;
}

bool valid_utf8_cut(const std::string& text, std::size_t take) noexcept {
    if (take >= text.size()) {
        return true;
    }
    return (static_cast<unsigned char>(text[take]) & 0xC0U) != 0x80U;
}

std::string bound_utf8(const std::string& text, std::size_t limit) {
    if (text.size() <= limit) {
        return text;
    }
    std::size_t take = limit;
    while (take > 0U && !valid_utf8_cut(text, take)) {
        --take;
    }
    return text.substr(0, take);
}

bool read_enum_array(const nlohmann::json& j, std::string_view key,
                     std::vector<ObserveDegradation>& out) noexcept {
    if (!j.is_object()) {
        return true;
    }
    const auto found = j.find(std::string(key));
    if (found == j.end()) {
        return true;
    }
    if (!found->is_array()) {
        return false;
    }
    std::vector<ObserveDegradation> parsed;
    parsed.reserve(found->size());
    for (const auto& entry : *found) {
        std::string_view text;
        ObserveDegradation value{};
        if (!json_enum_string(entry, text) || !from_string(text, value)) {
            return false;
        }
        parsed.push_back(value);
    }
    out = std::move(parsed);
    return true;
}

} // namespace

// --- enum conversions -------------------------------------------------------

void to_json(nlohmann::json& j, ObserveRunMode mode) {
    j = to_string(mode);
}
void from_json(const nlohmann::json& j, ObserveRunMode& out) noexcept {
    std::string_view text;
    ObserveRunMode parsed{};
    if (json_enum_string(j, text) && from_string(text, parsed)) {
        out = parsed;
    }
}

void to_json(nlohmann::json& j, LivenessState state) {
    j = to_string(state);
}
void from_json(const nlohmann::json& j, LivenessState& out) noexcept {
    std::string_view text;
    LivenessState parsed{};
    if (json_enum_string(j, text) && from_string(text, parsed)) {
        out = parsed;
    }
}

void to_json(nlohmann::json& j, ObserveDegradation value) {
    j = to_string(value);
}
void from_json(const nlohmann::json& j, ObserveDegradation& out) noexcept {
    std::string_view text;
    ObserveDegradation parsed{};
    if (json_enum_string(j, text) && from_string(text, parsed)) {
        out = parsed;
    }
}

void to_json(nlohmann::json& j, GapReason reason) {
    j = to_string(reason);
}
void from_json(const nlohmann::json& j, GapReason& out) noexcept {
    std::string_view text;
    GapReason parsed{};
    if (json_enum_string(j, text) && from_string(text, parsed)) {
        out = parsed;
    }
}

void to_json(nlohmann::json& j, SseEventType type) {
    j = to_string(type);
}
void from_json(const nlohmann::json& j, SseEventType& out) noexcept {
    std::string_view text;
    SseEventType parsed{};
    if (json_enum_string(j, text) && from_string(text, parsed)) {
        out = parsed;
    }
}

void to_json(nlohmann::json& j, HostWarningKind kind) {
    j = to_string(kind);
}
void from_json(const nlohmann::json& j, HostWarningKind& out) noexcept {
    std::string_view text;
    HostWarningKind parsed{};
    if (json_enum_string(j, text) && from_string(text, parsed)) {
        out = parsed;
    }
}

// --- simple structs ---------------------------------------------------------

std::string ApiError::to_string() const {
    return "ApiError(status=" + std::to_string(status) + ", code=" + code + ", message=" + message +
           ")";
}

void ApiError::bound_message() noexcept {
    if (message.size() <= 256U) {
        return;
    }
    message = bound_utf8(message, 256U);
}

void to_json(nlohmann::json& j, const ApiError& error) {
    j = nlohmann::json{{"status", error.status}, {"code", error.code}, {"message", error.message}};
}

void from_json(const nlohmann::json& j, ApiError& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    ApiError staged = out;
    std::int64_t status = staged.status;
    const std::string* code = json_string(j, "code");
    const std::string* message = json_string(j, "message");
    if (!json_i64(j, "status", status) || status < 100 || status > 599 || code == nullptr ||
        message == nullptr) {
        return;
    }
    staged.status = static_cast<int>(status);
    staged.code = *code;
    staged.message = *message;
    staged.bound_message();
    out = std::move(staged);
}

std::string SeriesGap::to_string() const {
    return "SeriesGap(reason=" + std::string(observe::to_string(reason)) +
           ", start_mono_ns=" + std::to_string(start_mono_ns) +
           ", end_mono_ns=" + std::to_string(end_mono_ns) + ")";
}

void to_json(nlohmann::json& j, const SeriesGap& gap) {
    j = nlohmann::json{{"reason", to_string(gap.reason)},
                       {"start_mono_ns", gap.start_mono_ns},
                       {"end_mono_ns", gap.end_mono_ns}};
}

void from_json(const nlohmann::json& j, SeriesGap& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    SeriesGap staged = out;
    std::int64_t start = staged.start_mono_ns;
    std::int64_t end = staged.end_mono_ns;
    const auto reason_it = j.find("reason");
    std::string_view reason_text;
    if (reason_it == j.end() || !json_enum_string(*reason_it, reason_text) ||
        !from_string(reason_text, staged.reason) || !json_i64(j, "start_mono_ns", start) ||
        !json_i64(j, "end_mono_ns", end)) {
        return;
    }
    staged.start_mono_ns = start;
    staged.end_mono_ns = end;
    out = std::move(staged);
}

std::string TimeBaseInfo::to_string() const {
    std::string out = "TimeBaseInfo(resolved=";
    out += resolved ? "true" : "false";
    out += ", utc_offset_ns=";
    out += utc_offset_ns.has_value() ? std::to_string(*utc_offset_ns) : "null";
    out += ", status=" + status + ", sync_mode=" + sync_mode +
           ", generation=" + std::to_string(generation) + ")";
    return out;
}

void to_json(nlohmann::json& j, const TimeBaseInfo& info) {
    j = nlohmann::json{{"resolved", info.resolved},
                       {"status", info.status},
                       {"sync_mode", info.sync_mode},
                       {"generation", info.generation}};
    if (info.resolved && info.utc_offset_ns.has_value()) {
        j["utc_offset_ns"] = *info.utc_offset_ns;
    } else {
        j["utc_offset_ns"] = nullptr;
    }
}

void from_json(const nlohmann::json& j, TimeBaseInfo& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    TimeBaseInfo staged = out;
    bool resolved = staged.resolved;
    const std::string* status = json_string(j, "status");
    const std::string* sync = json_string(j, "sync_mode");
    std::uint64_t generation = staged.generation;
    if (!json_bool(j, "resolved", resolved) || status == nullptr || sync == nullptr ||
        !json_u64(j, "generation", generation)) {
        return;
    }
    staged.resolved = resolved;
    staged.status = *status;
    staged.sync_mode = *sync;
    staged.generation = generation;
    const auto offset_it = j.find("utc_offset_ns");
    if (offset_it != j.end() && offset_it->is_number_integer()) {
        staged.utc_offset_ns = offset_it->get<std::int64_t>();
    } else if (!staged.resolved) {
        staged.utc_offset_ns.reset();
    }
    out = std::move(staged);
}

std::string ObserveLogRecord::to_string() const {
    return "ObserveLogRecord(seq=" + std::to_string(seq) + ", shard=" + std::to_string(shard) +
           ", slot=" + std::to_string(slot) + ", mono_ns=" + std::to_string(mono_ns) +
           ", level=" + std::string(core::to_string(level)) +
           ", line=" + std::to_string(file_line) + ", message=" + message + ")";
}

void to_json(nlohmann::json& j, const ObserveLogRecord& record) {
    j = nlohmann::json{
        {"seq", record.seq},
        {"shard", record.shard},
        {"slot", record.slot},
        {"mono_ns", record.mono_ns},
        {"utc_ns", record.utc_resolved() ? nlohmann::json(record.utc_ns) : nlohmann::json(nullptr)},
        {"level", core::to_string(record.level)},
        {"file_line", record.file_line},
        {"message", record.message}};
}

bool read_record_utc(const nlohmann::json& j, std::int64_t& target) noexcept {
    const auto utc_it = j.find("utc_ns");
    if (utc_it == j.end()) {
        return false;
    }
    if (utc_it->is_null()) {
        target = INT64_MIN;
        return true;
    }
    if (!utc_it->is_number_integer()) {
        return false;
    }
    target = utc_it->get<std::int64_t>();
    return true;
}

bool read_record_shard(const nlohmann::json& j, std::uint8_t& shard) noexcept {
    const auto shard_it = j.find("shard");
    if (shard_it == j.end() || !shard_it->is_number_unsigned() ||
        shard_it->get<std::uint64_t>() > 255U) {
        return false;
    }
    shard = static_cast<std::uint8_t>(shard_it->get<std::uint64_t>());
    return true;
}

bool from_json_strict(const nlohmann::json& j, ObserveLogRecord& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    ObserveLogRecord staged = out;
    std::int64_t slot = staged.slot;
    std::int64_t line = staged.file_line;
    const std::string* message = json_string(j, "message");
    const std::string* level = json_string(j, "level");
    if (message == nullptr || level == nullptr || !core::from_string(*level, staged.level)) {
        return false;
    }
    if (!json_u64(j, "seq", staged.seq) || !json_i64(j, "slot", slot) || slot < 0 || slot > 65535 ||
        !json_u64(j, "mono_ns", staged.mono_ns) || !json_i64(j, "file_line", line) || line < 0 ||
        line > 0x7fffffffLL) {
        return false;
    }
    if (!read_record_shard(j, staged.shard) || !read_record_utc(j, staged.utc_ns)) {
        return false;
    }
    staged.slot = static_cast<std::uint16_t>(slot);
    staged.file_line = static_cast<std::uint32_t>(line);
    staged.message = bound_utf8(*message, 960U);
    out = std::move(staged);
    return true;
}

void from_json(const nlohmann::json& j, ObserveLogRecord& out) noexcept {
    ObserveLogRecord staged{};
    if (from_json_strict(j, staged)) {
        out = std::move(staged);
    }
}

std::string HostWarning::to_string() const {
    return "HostWarning(kind=" + std::string(observe::to_string(kind)) + ", subject=" + subject +
           ", detail=" + detail + ", cpu=" + std::to_string(cpu) +
           ", value=" + std::to_string(value) + ", threshold=" + std::to_string(threshold) +
           ", mono_ns=" + std::to_string(mono_ns) + ")";
}

void to_json(nlohmann::json& j, const HostWarning& warning) {
    j = nlohmann::json{{"kind", to_string(warning.kind)}, {"subject", warning.subject},
                       {"detail", warning.detail},        {"cpu", warning.cpu},
                       {"value", warning.value},          {"threshold", warning.threshold},
                       {"mono_ns", warning.mono_ns}};
}

void from_json(const nlohmann::json& j, HostWarning& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    HostWarning staged = out;
    const std::string* subject = json_string(j, "subject");
    const std::string* detail = json_string(j, "detail");
    const auto kind_it = j.find("kind");
    std::string_view kind_text;
    std::int64_t cpu = staged.cpu;
    if (subject == nullptr || detail == nullptr || kind_it == j.end() ||
        !json_enum_string(*kind_it, kind_text) || !from_string(kind_text, staged.kind) ||
        !json_double(j, "value", staged.value) || !json_double(j, "threshold", staged.threshold) ||
        !json_u64(j, "mono_ns", staged.mono_ns) || !json_i64(j, "cpu", cpu)) {
        return;
    }
    staged.subject = *subject;
    staged.detail = *detail;
    staged.cpu = static_cast<std::int32_t>(cpu);
    out = std::move(staged);
}

std::string HostSourceStatus::to_string() const {
    return "HostSourceStatus(id=" + id + ", path=" + path +
           ", available=" + (available ? "true" : "false") + ", error_class=" + error_class +
           ", detail=" + detail + ", last_update_mono_ns=" + std::to_string(last_update_mono_ns) +
           ")";
}

void to_json(nlohmann::json& j, const HostSourceStatus& status) {
    j = nlohmann::json{{"id", status.id},
                       {"path", status.path},
                       {"available", status.available},
                       {"error_class", status.error_class},
                       {"detail", status.detail},
                       {"last_update_mono_ns", status.last_update_mono_ns}};
}

void from_json(const nlohmann::json& j, HostSourceStatus& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    HostSourceStatus staged = out;
    const std::string* id = json_string(j, "id");
    const std::string* path = json_string(j, "path");
    const std::string* error_class = json_string(j, "error_class");
    const std::string* detail = json_string(j, "detail");
    if (id == nullptr || path == nullptr || error_class == nullptr || detail == nullptr ||
        !json_bool(j, "available", staged.available) ||
        !json_u64(j, "last_update_mono_ns", staged.last_update_mono_ns)) {
        return;
    }
    staged.id = *id;
    staged.path = *path;
    staged.error_class = *error_class;
    staged.detail = *detail;
    out = std::move(staged);
}

std::string SourceSummary::to_string() const {
    return "SourceSummary(id=" + id + ", state=" + state + ", fresh=" + (fresh ? "true" : "false") +
           ", last_update_mono_ns=" + std::to_string(last_update_mono_ns) +
           ", age_ns=" + std::to_string(age_ns) + ", ttl_ns=" + std::to_string(ttl_ns) +
           ", degradation=" + degradation + ")";
}

void to_json(nlohmann::json& j, const SourceSummary& summary) {
    j = nlohmann::json{{"id", summary.id},
                       {"state", summary.state},
                       {"fresh", summary.fresh},
                       {"last_update_mono_ns", summary.last_update_mono_ns},
                       {"last_update_utc_ns", summary.last_update_utc_ns == INT64_MIN
                                                  ? nlohmann::json(nullptr)
                                                  : nlohmann::json(summary.last_update_utc_ns)},
                       {"age_ns", summary.age_ns},
                       {"ttl_ns", summary.ttl_ns},
                       {"degradation", summary.degradation},
                       {"read_only", true}};
}

void from_json(const nlohmann::json& j, SourceSummary& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    SourceSummary staged = out;
    const std::string* id = json_string(j, "id");
    const std::string* state = json_string(j, "state");
    std::uint64_t last = staged.last_update_mono_ns;
    std::uint64_t age = staged.age_ns;
    std::uint64_t ttl = staged.ttl_ns;
    if (id == nullptr || state == nullptr || !json_bool(j, "fresh", staged.fresh) ||
        !json_u64(j, "last_update_mono_ns", last) || !json_u64(j, "age_ns", age) ||
        !json_u64(j, "ttl_ns", ttl)) {
        return;
    }
    staged.id = *id;
    staged.state = *state;
    staged.last_update_mono_ns = last;
    staged.age_ns = age;
    staged.ttl_ns = ttl;
    const auto utc_it = j.find("last_update_utc_ns");
    if (utc_it != j.end() && utc_it->is_number_integer()) {
        staged.last_update_utc_ns = utc_it->get<std::int64_t>();
    } else if (utc_it != j.end() && utc_it->is_null()) {
        staged.last_update_utc_ns = INT64_MIN;
    } else {
        return;
    }
    const std::string* degradation = json_string(j, "degradation");
    if (degradation != nullptr) {
        staged.degradation = *degradation;
    }
    staged.read_only = true;
    out = std::move(staged);
}

std::string LivenessAssessment::to_string() const {
    std::string out = "LivenessAssessment(subject=" + subject +
                      ", state=" + std::string(observe::to_string(state)) +
                      ", em_state=" + em_state + ", em_present=" + (em_present ? "true" : "false") +
                      ", em_fresh=" + (em_fresh ? "true" : "false") +
                      ", em_terminal=" + (em_terminal ? "true" : "false") +
                      ", proc_present=" + (proc_present ? "true" : "false") +
                      ", pid=" + std::to_string(pid) +
                      ", start_ticks=" + std::to_string(start_ticks) + ", phm_state=" + phm_state +
                      ", supervision=" + supervision + ", health=" + health +
                      ", claim_verified=" + (claim_verified ? "true" : "false") +
                      ", has_checkpoint=" + (has_checkpoint ? "true" : "false") +
                      ", suspended=" + (suspended ? "true" : "false") +
                      ", checkpoints_accepted_total=" + std::to_string(checkpoints_accepted_total) +
                      ", last_checkpoint_id=" + std::to_string(last_checkpoint_id) +
                      ", last_checkpoint_mono_ns=" + std::to_string(last_checkpoint_mono_ns) +
                      ", last_checkpoint_age_ms=";
    out += last_checkpoint_age_ms.has_value() ? std::to_string(*last_checkpoint_age_ms) : "null";
    out += ", application_phase=" + application_phase + ", degradations=[" +
           join_degradations(degradations) + "])";
    return out;
}

void to_json(nlohmann::json& j, const LivenessAssessment& value) {
    nlohmann::json degradations = nlohmann::json::array();
    for (const ObserveDegradation item : value.degradations) {
        degradations.push_back(to_string(item));
    }
    j = nlohmann::json{
        {"subject", value.subject},
        {"state", to_string(value.state)},
        {"derived_reason", value.derived_reason},
        {"em_state", value.em_state},
        {"em_present", value.em_present},
        {"em_fresh", value.em_fresh},
        {"em_terminal", value.em_terminal},
        {"proc_present", value.proc_present},
        {"proc_readable", value.proc_readable},
        {"pid", value.pid},
        {"start_ticks", value.start_ticks},
        {"phm_state", value.phm_state},
        {"phm_present", value.phm_present},
        {"phm_fresh", value.phm_fresh},
        {"phm_supervised", value.phm_supervised},
        {"supervision", value.supervision},
        {"health", value.health},
        {"health_reported", value.health_reported},
        {"claim_required", value.claim_required},
        {"claim_verified", value.claim_verified},
        {"checkpoint_rejections_total", value.checkpoint_rejections_total},
        {"has_checkpoint", value.has_checkpoint},
        {"suspended", value.suspended},
        {"checkpoints_accepted_total", value.checkpoints_accepted_total},
        {"last_checkpoint_id", value.last_checkpoint_id},
        {"last_checkpoint_mono_ns", value.last_checkpoint_mono_ns},
        {"last_checkpoint_age_ms", value.last_checkpoint_age_ms.has_value()
                                       ? nlohmann::json(*value.last_checkpoint_age_ms)
                                       : nlohmann::json(nullptr)},
        {"application_phase", value.application_phase},
        {"degradations", degradations}};
}

struct AssessmentText {
    const std::string* subject{};
    const std::string* derived_reason{};
    const std::string* em_state{};
    const std::string* phm_state{};
    const std::string* supervision{};
    const std::string* health{};
    const std::string* phase{};
};

bool read_assessment_text(const nlohmann::json& j, AssessmentText& text,
                          LivenessState& state) noexcept {
    text.subject = json_string(j, "subject");
    text.derived_reason = json_string(j, "derived_reason");
    text.em_state = json_string(j, "em_state");
    text.phm_state = json_string(j, "phm_state");
    text.supervision = json_string(j, "supervision");
    text.health = json_string(j, "health");
    text.phase = json_string(j, "application_phase");
    const auto state_it = j.find("state");
    std::string_view state_text;
    if (text.subject == nullptr || text.derived_reason == nullptr || text.em_state == nullptr ||
        text.phm_state == nullptr || text.supervision == nullptr || text.health == nullptr ||
        text.phase == nullptr || state_it == j.end() || !json_enum_string(*state_it, state_text) ||
        !from_string(state_text, state)) {
        return false;
    }
    return true;
}

struct AssessmentFlags {
    bool em_present{false};
    bool em_fresh{false};
    bool em_terminal{false};
    bool proc_present{false};
    bool proc_readable{false};
};

bool read_assessment_flags(const nlohmann::json& j, AssessmentFlags& flags) noexcept {
    flags.em_present = false;
    flags.em_fresh = false;
    flags.em_terminal = false;
    flags.proc_present = false;
    flags.proc_readable = false;
    return json_bool(j, "em_present", flags.em_present) &&
           json_bool(j, "em_fresh", flags.em_fresh) &&
           json_bool(j, "em_terminal", flags.em_terminal) &&
           json_bool(j, "proc_present", flags.proc_present) &&
           json_bool(j, "proc_readable", flags.proc_readable);
}

struct AssessmentNumbers {
    std::uint64_t pid{0};
    std::uint64_t start_ticks{0};
    std::uint64_t last_checkpoint_id{0};
    bool phm_present{false};
    bool phm_fresh{false};
    bool phm_supervised{false};
    bool health_reported{false};
    bool claim_required{false};
    bool claim_verified{false};
    bool has_checkpoint{false};
    bool suspended{false};
};

bool read_assessment_numbers(const nlohmann::json& j, AssessmentNumbers& n) noexcept {
    n.phm_present = false;
    n.phm_fresh = false;
    n.phm_supervised = false;
    n.health_reported = false;
    n.claim_required = false;
    n.claim_verified = false;
    n.has_checkpoint = false;
    n.suspended = false;
    return json_u64(j, "pid", n.pid) && json_u64(j, "start_ticks", n.start_ticks) &&
           json_bool(j, "phm_present", n.phm_present) && json_bool(j, "phm_fresh", n.phm_fresh) &&
           json_bool(j, "phm_supervised", n.phm_supervised) &&
           json_bool(j, "health_reported", n.health_reported) &&
           json_bool(j, "claim_required", n.claim_required) &&
           json_bool(j, "claim_verified", n.claim_verified) &&
           json_bool(j, "has_checkpoint", n.has_checkpoint) &&
           json_bool(j, "suspended", n.suspended) &&
           json_u64(j, "last_checkpoint_id", n.last_checkpoint_id);
}

bool read_assessment_counters(const nlohmann::json& j, LivenessAssessment& staged) noexcept {
    return json_u64(j, "checkpoint_rejections_total", staged.checkpoint_rejections_total) &&
           json_u64(j, "checkpoints_accepted_total", staged.checkpoints_accepted_total) &&
           json_u64(j, "last_checkpoint_mono_ns", staged.last_checkpoint_mono_ns);
}

bool read_assessment_age(const nlohmann::json& j, LivenessAssessment& staged) noexcept {
    const auto age_it = j.find("last_checkpoint_age_ms");
    if (age_it == j.end()) {
        return false;
    }
    if (age_it->is_null()) {
        staged.last_checkpoint_age_ms.reset();
        return true;
    }
    if (!age_it->is_number_unsigned()) {
        return false;
    }
    staged.last_checkpoint_age_ms = age_it->get<std::uint64_t>();
    return true;
}

void from_json(const nlohmann::json& j, LivenessAssessment& out) noexcept {
    if (!j.is_object()) {
        return;
    }
    LivenessAssessment staged = out;
    AssessmentText text{};
    AssessmentFlags flags{};
    AssessmentNumbers numbers{};
    if (!read_assessment_text(j, text, staged.state) || !read_assessment_flags(j, flags) ||
        !read_assessment_numbers(j, numbers) || !read_assessment_counters(j, staged) ||
        !read_assessment_age(j, staged)) {
        return;
    }
    staged.subject = *text.subject;
    staged.derived_reason = *text.derived_reason;
    staged.em_state = *text.em_state;
    staged.phm_state = *text.phm_state;
    staged.supervision = *text.supervision;
    staged.health = *text.health;
    staged.application_phase = *text.phase;
    staged.pid = static_cast<std::uint32_t>(numbers.pid);
    staged.start_ticks = numbers.start_ticks;
    staged.last_checkpoint_id = static_cast<std::uint32_t>(numbers.last_checkpoint_id);
    staged.em_present = flags.em_present;
    staged.em_fresh = flags.em_fresh;
    staged.em_terminal = flags.em_terminal;
    staged.proc_present = flags.proc_present;
    staged.proc_readable = flags.proc_readable;
    staged.phm_present = numbers.phm_present;
    staged.phm_fresh = numbers.phm_fresh;
    staged.phm_supervised = numbers.phm_supervised;
    staged.health_reported = numbers.health_reported;
    staged.claim_required = numbers.claim_required;
    staged.claim_verified = numbers.claim_verified;
    staged.has_checkpoint = numbers.has_checkpoint;
    staged.suspended = numbers.suspended;
    if (!read_enum_array(j, "degradations", staged.degradations)) {
        return;
    }
    out = std::move(staged);
}

namespace {

bool phm_contradicts(const LivenessAssessment& sources) noexcept {
    if (!sources.phm_present || !sources.phm_fresh || !sources.phm_supervised) {
        return false;
    }
    return sources.supervision == "Expired" || sources.supervision == "Exhausted";
}

bool is_em_live(const LivenessAssessment& sources) noexcept {
    return sources.em_present && sources.em_fresh && !sources.em_terminal;
}

bool has_contradiction(const LivenessAssessment& sources) noexcept {
    if (is_em_live(sources) && sources.proc_readable && !sources.proc_present) {
        return true;
    }
    if (sources.em_present && sources.em_fresh && sources.em_terminal && sources.proc_present) {
        return true;
    }
    return is_em_live(sources) && sources.proc_present && phm_contradicts(sources);
}

bool is_absent(const LivenessAssessment& sources) noexcept {
    return (sources.em_present && sources.em_fresh && sources.em_terminal) ||
           (sources.proc_readable && !sources.proc_present && !is_em_live(sources));
}

bool is_alive(const LivenessAssessment& sources) noexcept {
    return is_em_live(sources) && sources.proc_present && !phm_contradicts(sources);
}

const char* stale_reason(const LivenessAssessment& sources) noexcept {
    if (sources.em_present && !sources.em_fresh) {
        return "stale em snapshot";
    }
    if (sources.phm_present && !sources.phm_fresh) {
        return "stale phm snapshot";
    }
    if (sources.proc_present && !sources.em_present) {
        return "proc only";
    }
    return nullptr;
}

void update_checkpoint_and_phase(LivenessAssessment& sources, std::uint64_t now_mono_ns) noexcept {
    if (!sources.em_present || !sources.em_fresh) {
        sources.application_phase = "unknown";
    }
    if (sources.has_checkpoint && sources.phm_supervised && sources.phm_fresh &&
        sources.last_checkpoint_mono_ns != 0U && now_mono_ns >= sources.last_checkpoint_mono_ns) {
        sources.last_checkpoint_age_ms =
            (now_mono_ns - sources.last_checkpoint_mono_ns) / 1000000ULL;
    } else {
        sources.last_checkpoint_age_ms.reset();
    }
}

void set_state(LivenessAssessment& sources, LivenessState state, const char* reason) {
    sources.state = state;
    sources.derived_reason = reason;
}

} // namespace

LivenessAssessment derive_liveness(LivenessAssessment sources, std::uint64_t now_mono_ns) noexcept {
    update_checkpoint_and_phase(sources, now_mono_ns);
    if (has_contradiction(sources)) {
        set_state(sources, LivenessState::Conflict, "sources disagree");
    } else if (is_absent(sources)) {
        set_state(sources, LivenessState::Absent,
                  sources.em_terminal ? "em terminal" : "no matching proc identity");
    } else if (is_alive(sources)) {
        set_state(sources, LivenessState::Alive, "fresh em and matching proc");
    } else if (const char* reason = stale_reason(sources); reason != nullptr) {
        set_state(sources, LivenessState::Stale, reason);
    } else {
        set_state(sources, LivenessState::Unknown, "no usable source");
    }
    return sources;
}

std::string LiveRingConfig::to_string() const {
    return "LiveRingConfig(sample_interval_ms=" + std::to_string(sample_interval_ms) +
           ", window_minutes=" + std::to_string(window_minutes) +
           ", max_series=" + std::to_string(max_series) +
           ", event_slots=" + std::to_string(event_slots) +
           ", gaps_per_series=" + std::to_string(gaps_per_series) + ")";
}

core::Status LiveRingConfig::validate() const noexcept {
    if (sample_interval_ms < 100U || sample_interval_ms > 60000U || window_minutes < 1U ||
        window_minutes > 1440U || max_series < 1U || max_series > 1024U || event_slots == 0U ||
        gaps_per_series == 0U) {
        return std::unexpected(core::ErrorCode::InvalidArgument);
    }
    return {};
}

std::uint32_t LiveRingConfig::window_samples() const noexcept {
    const std::uint64_t minutes = window_minutes;
    const std::uint64_t samples_per_minute = 60000ULL / sample_interval_ms;
    const std::uint64_t total = minutes * (samples_per_minute == 0U ? 1U : samples_per_minute);
    return static_cast<std::uint32_t>(total > 0xFFFFFFFFULL ? 0xFFFFFFFFULL : total);
}

void to_json(nlohmann::json& j, const LiveRingConfig& config) {
    j = nlohmann::json{{"sample_interval_ms", config.sample_interval_ms},
                       {"window_minutes", config.window_minutes},
                       {"max_series", config.max_series},
                       {"event_slots", config.event_slots},
                       {"gaps_per_series", config.gaps_per_series}};
}

bool from_json_strict(const nlohmann::json& j, LiveRingConfig& out) noexcept {
    if (!j.is_object()) {
        return false;
    }
    LiveRingConfig staged = out;
    std::uint64_t interval = staged.sample_interval_ms;
    std::uint64_t window = staged.window_minutes;
    std::uint64_t series = staged.max_series;
    if (!json_u64(j, "sample_interval_ms", interval) || !json_u64(j, "window_minutes", window) ||
        !json_u64(j, "max_series", series)) {
        return false;
    }
    staged.sample_interval_ms = static_cast<std::uint32_t>(interval);
    staged.window_minutes = static_cast<std::uint32_t>(window);
    staged.max_series = static_cast<std::uint32_t>(series);
    if (j.contains("event_slots") || j.contains("gaps_per_series")) {
        std::uint64_t event_slots = staged.event_slots;
        std::uint64_t gaps = staged.gaps_per_series;
        if (!json_u64(j, "event_slots", event_slots) || !json_u64(j, "gaps_per_series", gaps)) {
            return false;
        }
        staged.event_slots = static_cast<std::uint32_t>(event_slots);
        staged.gaps_per_series = static_cast<std::uint32_t>(gaps);
    }
    if (!staged.validate()) {
        return false;
    }
    out = staged;
    return true;
}

void from_json(const nlohmann::json& j, LiveRingConfig& out) noexcept {
    LiveRingConfig staged{};
    if (from_json_strict(j, staged)) {
        out = staged;
    }
}

} // namespace nexigen::observe
