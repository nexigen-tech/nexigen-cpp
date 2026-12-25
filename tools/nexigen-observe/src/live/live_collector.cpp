// nexigen::observe — read-only live COM collector implementation.
#include "nexigen/observe/live_collector.hpp"

#include <chrono>
#include <fstream>
#include <cstdlib>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/time_base_access.hpp>
#include <nexigen/com/event/event.hpp>
#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/callback_progression.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/com/pubsub/subscriber.hpp>
#include <nexigen/com/pubsub/waitset.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>
#include <nexigen/exec/suite/suite_status_snapshot.hpp>
#include <nexigen/metrics/metric_frame.hpp>
#include <nexigen/phm/phm_status_snapshot.hpp>
#include <nexigen/recorder/recorder_status.hpp>

namespace nexigen::observe {

namespace {

constexpr std::uint64_t kMetricsSubscriberDepth = 256U;

std::string env_run_id() {
    const char* value = std::getenv("NEXIGEN_RUN_ID");
    return value == nullptr ? std::string{} : std::string(value);
}

void add_cpu_if_valid(runtime::CpuSet& set, int cpu) {
    if (cpu >= 0 && static_cast<std::uint32_t>(cpu) <= runtime::CpuSet::max_cpu_id) {
        static_cast<void>(set.add(static_cast<std::uint32_t>(cpu)));
    }
}

std::string trim_token(std::string token) {
    while (!token.empty() && token.front() == ' ')
        token.erase(token.begin());
    while (!token.empty() && token.back() == ' ')
        token.pop_back();
    return token;
}

void parse_cpu_token_into_set(const std::string& token, runtime::CpuSet& set) {
    if (token.empty()) return;
    const std::size_t dash = token.find('-');
    if (dash == std::string::npos) {
        add_cpu_if_valid(set, std::atoi(token.c_str()));
        return;
    }
    const int first = std::atoi(token.substr(0, dash).c_str());
    const int last = std::atoi(token.substr(dash + 1).c_str());
    for (int cpu = first; cpu <= last && cpu - first < 4096; ++cpu)
        add_cpu_if_valid(set, cpu);
}

void parse_cpu_list_into_set(const nlohmann::json& value, runtime::CpuSet& set) {
    if (value.is_array()) {
        for (const auto& item : value) {
            if (item.is_number_unsigned()) {
                add_cpu_if_valid(set, static_cast<int>(item.get<std::uint64_t>()));
            }
        }
        return;
    }
    if (!value.is_string()) return;
    const std::string text = value.get<std::string>();
    std::size_t pos = 0U;
    while (pos <= text.size()) {
        const std::size_t comma = text.find(',', pos);
        const std::size_t end = comma == std::string::npos ? text.size() : comma;
        parse_cpu_token_into_set(trim_token(text.substr(pos, end - pos)), set);
        if (comma == std::string::npos) break;
        pos = comma + 1U;
    }
}

bool json_policy_is_rt(const nlohmann::json& object) {
    if (!object.is_object()) return false;
    const auto policy = object.find("policy");
    if (policy == object.end() || !policy->is_string()) return false;
    const std::string text = policy->get<std::string>();
    return text == "fifo" || text == "rr";
}

bool app_requests_rt(const nlohmann::json& app) {
    bool rt = json_policy_is_rt(app);
    const auto allow = app.find("allow_rt_priority");
    if (allow != app.end() && allow->is_boolean() && allow->get<bool>()) rt = true;
    return rt;
}

void append_thread_rt_cpus(const nlohmann::json& app, runtime::CpuSet& set) {
    for (const char* thread_key : {"main_thread", "bg_thread"}) {
        const auto thread = app.find(thread_key);
        if (thread == app.end() || !thread->is_object() || !json_policy_is_rt(*thread)) continue;
        const auto cpus = thread->find("cpus");
        if (cpus != thread->end()) parse_cpu_list_into_set(*cpus, set);
    }
}

void append_app_rt_cpus(const nlohmann::json& app, runtime::CpuSet& set) {
    if (!app.is_object()) return;
    append_thread_rt_cpus(app, set);
    if (app_requests_rt(app)) {
        const auto cpus = app.find("cpus");
        if (cpus != app.end()) parse_cpu_list_into_set(*cpus, set);
    }
}

void append_suite_doc_rt_cpus(const nlohmann::json& doc, runtime::CpuSet& set) {
    if (!doc.is_object()) return;
    for (const char* key : {"apps", "daemons"}) {
        const auto list = doc.find(key);
        if (list == doc.end() || !list->is_array()) continue;
        for (const auto& app : *list)
            append_app_rt_cpus(app, set);
    }
}

runtime::CpuSet suite_rt_cpus(const std::string& run_dir, const std::string& session_path) {
    runtime::CpuSet set{};
    for (const std::string& base : {run_dir, session_path}) {
        if (base.empty()) continue;
        std::ifstream file(base + "/suite.json", std::ios::in | std::ios::binary);
        if (!file) continue;
        std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false);
        append_suite_doc_rt_cpus(doc, set);
    }
    return set;
}

} // namespace

struct LiveCollector::Impl {
    const ObserveConfig& config;
    LiveModel& model;
    ObserveLog& log;
    std::string run_id;
    std::string suite_id;
    std::string error_text;
    std::unique_ptr<com::Node> node;

    std::optional<com::FieldListener<exec::SuiteStatusSnapshot>> em;
    std::optional<com::FieldListener<phm::PhmStatusSnapshot>> phm;
    std::optional<com::FieldListener<contracts::SmStatusSnapshot>> sm;
    std::optional<com::Subscriber<recorder::RecorderStatus>> recorder;
    std::optional<com::Subscriber<metrics::MetricFrame, com::TransportHeader>> metrics;

    std::optional<com::EventListener> em_event;
    std::optional<com::EventListener> phm_event;
    std::optional<com::EventListener> sm_event;
    std::optional<com::EventListener> recorder_event;
    std::optional<com::EventListener> metrics_event;
    std::optional<com::WaitSet> waitset;
    std::vector<com::WaitSetGuard> guards;

    std::optional<chrono::time_base_access::TimeBaseSegment> time_base_segment;
    std::string time_base_attempted;
    std::optional<HostCollector> host_collector;
    bool em_was_available{false};
    bool phm_was_available{false};
    bool sm_was_available{false};
    bool recorder_was_available{false};
    bool metrics_available{false};
    std::uint64_t last_host_collect_ns{0};

    Impl(const ObserveConfig& c, LiveModel& m, ObserveLog& l, std::string rid)
        : config(c), model(m), log(l), run_id(std::move(rid)) {
        if (run_id.empty()) {
            run_id = model.run_id();
        }
        if (run_id.empty()) {
            run_id = env_run_id();
        }
        suite_id = model.suite_id();
    }

    std::string service(std::string_view stream) const {
        if (run_id.empty()) {
            return "Nexigen/" + std::string(stream);
        }
        return "Nexigen/" + run_id + "/" + std::string(stream);
    }

    template <class T>
    void open_field_listener(std::optional<com::FieldListener<T>>& target, std::string_view stream,
                             bool& was_available, std::string_view opened_message) {
        if (target.has_value()) {
            return;
        }
        auto name = com::ServiceName::create(service(stream).c_str());
        if (!name) {
            return;
        }
        auto listener = com::FieldListener<T>::open(*node, *name);
        if (!listener) {
            return;
        }
        target.emplace(std::move(*listener));
        if (!was_available) {
            log.log(ObserveRole::Collector, core::LogLevel::Info, __LINE__, opened_message);
            was_available = true;
        }
    }

    void open_recorder_channel() {
        if (recorder.has_value()) {
            return;
        }
        auto name = com::ServiceName::create(service("RecorderStatus").c_str());
        if (!name) {
            return;
        }
        com::PublishSubscribeOptions options{};
        options.history_size = 1U;
        options.subscriber_history_request = 1U;
        auto subscriber = com::Subscriber<recorder::RecorderStatus>::create(*node, *name, options);
        if (!subscriber) {
            return;
        }
        recorder.emplace(std::move(*subscriber));
        if (!recorder_was_available) {
            log.log(ObserveRole::Collector, core::LogLevel::Info, __LINE__,
                    "Recorder status channel opened");
            recorder_was_available = true;
        }
    }

    void open_status_channels() {
        open_field_listener(em, "EM/Status", em_was_available, "EM status channel opened");
        open_field_listener(phm, "PHM/Status", phm_was_available, "PHM status channel opened");
        open_field_listener(sm, "SM/Status", sm_was_available, "SM status channel opened");
        open_recorder_channel();
    }

    void drain_metrics(std::uint64_t now_mono_ns) {
        if (!metrics.has_value()) {
            return;
        }
        for (;;) {
            auto got = metrics->receive();
            if (!got || !got->has_value()) {
                break;
            }
            const metrics::MetricFrame& frame = (*got)->payload();
            model.ingest_metric_frame(frame, now_mono_ns);
            if (!metrics_available) {
                metrics_available = true;
                log.log(ObserveRole::Collector, core::LogLevel::Info, __LINE__,
                        "metrics subscriber active");
            }
        }
    }

    void read_time_base(std::uint64_t now_mono_ns) {
        if (!time_base_segment.has_value()) {
            if (suite_id.empty() && run_id.empty()) {
                model.ingest_time_base(nullptr, false, now_mono_ns);
                return;
            }
            const std::string candidate = suite_id.empty() ? run_id : suite_id;
            if (time_base_attempted != candidate) {
                time_base_attempted = candidate;
                const std::string name = "/nexigen-timebase-" + candidate;
                auto attached = chrono::time_base_access::TimeBaseSegment::attach(name);
                if (!attached) {
                    auto fallback =
                        chrono::time_base_access::TimeBaseSegment::attach("/nexigen-timebase");
                    if (fallback) {
                        time_base_segment.emplace(std::move(*fallback));
                    }
                } else {
                    time_base_segment.emplace(std::move(*attached));
                }
            }
        }
        if (!time_base_segment.has_value() || time_base_segment->block() == nullptr) {
            model.ingest_time_base(nullptr, false, now_mono_ns);
            return;
        }
        const chrono::time_base_access::TimeBaseReader reader(*time_base_segment->block());
        chrono::TimeBaseBlock copy{};
        if (reader.read(copy)) {
            model.ingest_time_base(&copy, true, now_mono_ns);
        } else {
            model.ingest_time_base(nullptr, false, now_mono_ns);
        }
    }
};

LiveCollector::LiveCollector(const ObserveConfig& config, LiveModel& model, ObserveLog& log,
                             std::string run_id)
    : impl_(std::make_unique<Impl>(config, model, log, std::move(run_id))) {}

LiveCollector::~LiveCollector() = default;

namespace {

void ensure_host_collector(LiveCollector::Impl& impl) {
    if (impl.host_collector.has_value()) return;
    HostCollectorOptions options{};
    options.rt_cpus = suite_rt_cpus(impl.config.run_dir, impl.config.session_path);
    if (options.rt_cpus.count() == 0U) {
        options.rt_cpus = suite_rt_cpus(impl.model.run_dir(), impl.model.session_path());
    }
    impl.host_collector.emplace(options);
}

void attach_waitset_events(LiveCollector::Impl& impl) {
    auto waitset = com::WaitSet::create_without_signal_handling();
    if (!waitset) return;
    impl.waitset.emplace(std::move(*waitset));
    auto attach = [&](const std::optional<com::EventListener>& listener) {
        if (!listener.has_value()) return;
        auto guard = impl.waitset->attach_notification(*listener);
        if (guard) impl.guards.push_back(std::move(*guard));
    };
    attach(impl.em_event);
    attach(impl.phm_event);
    attach(impl.sm_event);
    attach(impl.recorder_event);
    attach(impl.metrics_event);
    auto interval =
        impl.waitset->attach_interval(std::chrono::milliseconds(impl.config.sample_interval_ms));
    if (interval) impl.guards.push_back(std::move(*interval));
}

} // namespace

core::Status LiveCollector::initialize(std::string& error) {
    Impl& impl = *impl_;
    ensure_host_collector(impl);
    auto node = com::Node::create();
    if (!node) {
        error = "cannot create COM node for live collection";
        impl.error_text = error;
        return std::unexpected(core::ErrorCode::SystemError);
    }
    impl.node = std::make_unique<com::Node>(std::move(*node));
    if (auto name = com::ServiceName::create(impl.service("Metrics").c_str())) {
        auto subscriber = com::Subscriber<metrics::MetricFrame, com::TransportHeader>::create(
            *impl.node, *name, kMetricsSubscriberDepth, kMetricsSubscriberDepth);
        if (subscriber) {
            impl.metrics.emplace(std::move(*subscriber));
        }
    }
    const std::string metrics_event = impl.service("Metrics") + "Event";
    if (auto event_name = com::ServiceName::create(metrics_event.c_str())) {
        auto listener = com::EventListener::create(*impl.node, *event_name);
        if (listener) {
            impl.metrics_event.emplace(std::move(*listener));
        }
    }
    auto event_listener = [&](std::string_view base, std::optional<com::EventListener>& target) {
        const std::string name = impl.service(base) + "/Event";
        if (auto event_name = com::ServiceName::create(name.c_str())) {
            auto listener = com::EventListener::create(*impl.node, *event_name);
            if (listener) {
                target.emplace(std::move(*listener));
            }
        }
    };
    event_listener("EM/Status", impl.em_event);
    event_listener("PHM/Status", impl.phm_event);
    event_listener("SM/Status", impl.sm_event);
    {
        const std::string name = impl.service("RecorderStatus") + "Event";
        if (auto event_name = com::ServiceName::create(name.c_str())) {
            auto listener = com::EventListener::create(*impl.node, *event_name);
            if (listener) {
                impl.recorder_event.emplace(std::move(*listener));
            }
        }
    }
    attach_waitset_events(impl);
    impl.open_status_channels();
    return {};
}

core::Status LiveCollector::on_start() noexcept {
    std::string error;
    const core::Status started = initialize(error);
    if (!started) {
        impl_->error_text = error;
        return started;
    }
    return {};
}

void LiveCollector::poll_once(std::uint64_t now_mono_ns) {
    Impl& impl = *impl_;
    if (!impl.node) {
        impl.model.refresh(now_mono_ns);
        return;
    }
    impl.open_status_channels();
    if (impl.em.has_value()) {
        impl.model.ingest_em(impl.em->get(), now_mono_ns);
    }
    if (impl.phm.has_value()) {
        impl.model.ingest_phm(impl.phm->get(), now_mono_ns);
    }
    if (impl.sm.has_value()) {
        impl.model.ingest_sm(impl.sm->get(), now_mono_ns);
    }
    if (impl.recorder.has_value()) {
        for (;;) {
            auto got = impl.recorder->receive();
            if (!got || !got->has_value()) {
                break;
            }
            const recorder::RecorderStatus& status = (*got)->payload();
            impl.model.ingest_recorder(status, now_mono_ns);
        }
    }
    impl.drain_metrics(now_mono_ns);
    impl.read_time_base(now_mono_ns);
    if (impl.last_host_collect_ns == 0U || now_mono_ns < impl.last_host_collect_ns ||
        now_mono_ns - impl.last_host_collect_ns >=
            static_cast<std::uint64_t>(impl.config.sample_interval_ms) * 1000000ULL) {
        if (!impl.host_collector.has_value()) {
            impl.host_collector.emplace();
        }
        impl.model.ingest_host(impl.host_collector->collect(now_mono_ns), now_mono_ns);
        impl.last_host_collect_ns = now_mono_ns;
    }
    impl.model.refresh(now_mono_ns);
}

void LiveCollector::run(std::stop_token stop) noexcept {
    Impl& impl = *impl_;
    while (!stop.stop_requested()) {
        if (impl.waitset.has_value() && !impl.waitset->is_empty()) {
            auto callback = [](com::WaitSetAttachmentId) noexcept {
                return com::CallbackProgression::Continue;
            };
            static_cast<void>(impl.waitset->wait_and_process_once_with_timeout(
                callback, std::chrono::milliseconds(250)));
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        const std::uint64_t now = observe_mono_now_ns();
        poll_once(now);
    }
}

bool LiveCollector::com_initialized() const noexcept {
    return impl_->node != nullptr;
}

std::size_t LiveCollector::open_status_channels() const noexcept {
    std::size_t count = 0U;
    if (impl_->em.has_value()) ++count;
    if (impl_->phm.has_value()) ++count;
    if (impl_->sm.has_value()) ++count;
    if (impl_->recorder.has_value()) ++count;
    if (impl_->metrics.has_value()) ++count;
    return count;
}

} // namespace nexigen::observe
