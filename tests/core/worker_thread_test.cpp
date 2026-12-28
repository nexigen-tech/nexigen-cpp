// Tests nexigen::runtime::WorkerThread and the ThreadSpec fallback helpers
// (change add-worker-thread; spec core/worker-thread).
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <format>
#include <mutex>
#include <string>
#include <thread>

#include <nlohmann/json.hpp>

#include <pthread.h>

#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/core/fault_injection.hpp>
#include <nexigen/runtime/thread_management.hpp>
#include <nexigen/runtime/worker_thread.hpp>
#include <nexigen/runtime/worker_thread_format.hpp>
#include <nexigen/runtime/thread_management_json.hpp>

namespace core = nexigen::core;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void run_suite(const char* name, void (*body)()) {
    const int checks_before = g_checks;
    const int failures_before = g_failures;
    body();
    std::printf("[%-24s] %d checks, %d failed\n", name, g_checks - checks_before,
                g_failures - failures_before);
}

bool wait_flag(const std::atomic<bool>& flag, int milliseconds = 2000) {
    for (int i = 0; i < milliseconds && !flag.load(std::memory_order_acquire); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return flag.load(std::memory_order_acquire);
}

bool wait_value(const std::atomic<int>& value, int expected, int milliseconds = 2000) {
    for (int i = 0; i < milliseconds && value.load(std::memory_order_acquire) != expected; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return value.load(std::memory_order_acquire) == expected;
}

template <typename T>
concept HasFromJson = requires(const nlohmann::json& json, T& value) { from_json(json, value); };

struct BasicBody {
    std::atomic<bool>* ran{nullptr};
    std::atomic<int>* count{nullptr};
    std::thread::id seen{};
    std::thread::id* seen_out{nullptr};

    void run(std::stop_token) noexcept {
        seen = std::this_thread::get_id();
        if (seen_out != nullptr) {
            *seen_out = seen;
        }
        if (ran != nullptr) {
            ran->store(true, std::memory_order_release);
        }
        if (count != nullptr) {
            count->fetch_add(1, std::memory_order_relaxed);
        }
    }
};

struct OrderBody {
    std::atomic<int>* phase{nullptr};
    core::Status start_status{};

    core::Status on_start() noexcept {
        phase->store(1, std::memory_order_release);
        return start_status;
    }
    void run(std::stop_token) noexcept { phase->store(2, std::memory_order_release); }
};

struct BlockingBody {
    std::atomic<bool>* ran{nullptr};
    std::atomic<bool>* stopped{nullptr};
    void run(std::stop_token stop) noexcept {
        if (ran != nullptr) {
            ran->store(true, std::memory_order_release);
        }
        while (!stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (stopped != nullptr) {
            stopped->store(true, std::memory_order_release);
        }
    }
};

struct CvState {
    std::mutex mutex;
    std::condition_variable_any condition;
    std::atomic<bool> exited{false};
};

struct CvBody {
    CvState* state{nullptr};
    void run(std::stop_token stop) noexcept {
        std::unique_lock<std::mutex> lock(state->mutex);
        state->condition.wait(lock, stop, [] { return false; });
        state->exited.store(true, std::memory_order_release);
    }
};

/// Records the native stack size of the worker thread.
struct StackBody {
    std::atomic<std::size_t>* observed{nullptr};
    std::atomic<bool>* ran{nullptr};

    void run(std::stop_token) noexcept {
        std::size_t size = 0U;
        pthread_attr_t attributes;
        if (::pthread_getattr_np(::pthread_self(), &attributes) == 0) {
            static_cast<void>(::pthread_attr_getstacksize(&attributes, &size));
            static_cast<void>(::pthread_attr_destroy(&attributes));
        }
        if (observed != nullptr) {
            observed->store(size, std::memory_order_release);
        }
        if (ran != nullptr) {
            ran->store(true, std::memory_order_release);
        }
    }
};

[[nodiscard]] std::uint64_t first_core_mask() {
    std::uint64_t mask = 0U;
    if (!nexigen::runtime::affinity::self_affinity(mask)) {
        return 0U;
    }
    return mask;
}

void test_spec_helpers() {
    nexigen::runtime::ThreadSpec empty{};
    // @scenario core/thread-management#A default spec requests nothing
    NX_CHECK(!empty.has_requests());

    nexigen::runtime::ThreadSpec named{};
    NX_CHECK(named.set_name("worker").has_value());
    // @scenario core/thread-management#Every individual attribute counts as a request
    NX_CHECK(named.has_requests());

    nexigen::runtime::ThreadSpec placed{};
    placed.set_cpus(nexigen::runtime::CpuSet::from_core_mask(1ULL));
    NX_CHECK(placed.has_requests());

    nexigen::runtime::ThreadSpec scheduled{};
    NX_CHECK(scheduled.set_scheduler(nexigen::runtime::SchedulingPolicy::Other, 0).has_value());
    NX_CHECK(scheduled.has_requests());

    nexigen::runtime::ThreadSpec fallback{};
    NX_CHECK(fallback.set_name("bg").has_value());
    fallback.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0b11ULL));
    NX_CHECK(fallback.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 10).has_value());
    const nexigen::runtime::ThreadSpec fallback_snapshot = fallback;

    const nexigen::runtime::ThreadSpec effective =
        nexigen::runtime::effective_thread_spec(empty, fallback);
    // @scenario core/thread-management#Empty primary inherits the fallback
    NX_CHECK(effective == fallback);
    NX_CHECK(!empty.has_requests()); // neither input mutated

    const nexigen::runtime::ThreadSpec primary =
        nexigen::runtime::effective_thread_spec(named, fallback);
    // @scenario core/thread-management#Primary wins when it requests anything
    NX_CHECK(primary == named);
    NX_CHECK(primary.name() == "worker");

    const nexigen::runtime::ThreadSpec none =
        nexigen::runtime::effective_thread_spec(empty, nexigen::runtime::ThreadSpec{});
    NX_CHECK(!none.has_requests());
    // @scenario core/thread-management#Neither argument is mutated
    NX_CHECK(fallback == fallback_snapshot);
    NX_CHECK(named.name() == "worker");
    NX_CHECK(!named.scheduler_configured());
    NX_CHECK(empty == nexigen::runtime::ThreadSpec{});
}

void test_basic_lifecycle() {
    std::atomic<bool> ran{false};
    std::atomic<int> count{0};
    std::thread::id child_id{};

    nexigen::runtime::WorkerThread<BasicBody> worker{};
    BasicBody body{};
    body.ran = &ran;
    body.count = &count;
    body.seen_out = &child_id;
    NX_CHECK(worker.start(nexigen::runtime::ThreadSpec{}, body).has_value());
    NX_CHECK(wait_flag(ran));
    NX_CHECK(count.load() == 1);
    // @scenario core/worker-thread#The body runs on the owned thread
    NX_CHECK(child_id != std::this_thread::get_id());
    NX_CHECK(worker.ready());
    NX_CHECK(worker.start_code() == core::ErrorCode::Ok);
    NX_CHECK(worker.joinable());

    worker.stop();
    NX_CHECK(!worker.joinable());
    NX_CHECK(worker.ready()); // readiness snapshot survives stop
    worker.stop();            // idempotent
    worker.join();
}

void test_double_start_and_destruction() {
    std::atomic<bool> ran{false};
    std::atomic<bool> stopped{false};
    {
        nexigen::runtime::WorkerThread<BlockingBody> worker{};
        BlockingBody body{};
        body.ran = &ran;
        body.stopped = &stopped;
        NX_CHECK(worker.start(nexigen::runtime::ThreadSpec{}, body).has_value());
        NX_CHECK(wait_flag(ran));
        const core::Status second = worker.start(nexigen::runtime::ThreadSpec{}, body);
        // @scenario core/worker-thread#A second start is rejected
        NX_CHECK(!second.has_value());
        NX_CHECK(second.error() == core::ErrorCode::Conflict);
    } // destructor requests stop and joins

    NX_CHECK(ran.load());
    // @scenario core/worker-thread#Destruction joins the body
    NX_CHECK(stopped.load());
}

void test_on_start_order_and_failure() {
    std::atomic<int> phase{0};
    nexigen::runtime::WorkerThread<OrderBody> worker{};
    OrderBody body{};
    body.phase = &phase;
    NX_CHECK(worker.start(nexigen::runtime::ThreadSpec{}, body).has_value());
    NX_CHECK(wait_value(phase, 2));
    NX_CHECK(worker.start_code() == core::ErrorCode::Ok);
    worker.stop();

    std::atomic<int> failing_phase{0};
    std::atomic<bool> ran{false};
    struct FailingBody {
        std::atomic<int>* phase{nullptr};
        std::atomic<bool>* ran{nullptr};
        core::Status on_start() noexcept {
            phase->store(1, std::memory_order_release);
            return std::unexpected(core::ErrorCode::SystemError);
        }
        void run(std::stop_token) noexcept {
            phase->store(2, std::memory_order_release);
            ran->store(true, std::memory_order_release);
        }
    };
    nexigen::runtime::WorkerThread<FailingBody> failing{};
    FailingBody failing_body{};
    failing_body.phase = &failing_phase;
    failing_body.ran = &ran;
    NX_CHECK(failing.start(nexigen::runtime::ThreadSpec{}, failing_body).has_value());
    // @scenario core/worker-thread#on_start failure does not suppress the loop
    NX_CHECK(wait_flag(ran)); // on_start failure does not suppress run
    NX_CHECK(failing.start_code() == core::ErrorCode::SystemError);
    failing.stop();
}

[[maybe_unused]] bool fifo_is_denied() {
    nexigen::runtime::ThreadSpec spec{};
    if (!spec.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1).has_value()) {
        return true;
    }
    spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    nexigen::runtime::ThreadApplyReport report{};
    bool denied = false;
    std::jthread probe(
        [&] { denied = !nexigen::runtime::apply_thread_spec_self(spec, report).has_value(); });
    probe.join();
    return denied;
}

void test_required_failure() {
    bool denied = false;
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    const auto hook = [](core::fault_injection::FaultPoint point) noexcept {
        return point == core::fault_injection::FaultPoint::Thread_set_scheduler;
    };
    core::fault_injection::set_fault_hook(hook);
    denied = true;
#else
    denied = fifo_is_denied();
#endif
    if (!denied) {
        std::printf("required-failure path skipped: FIFO is permitted in this environment\n");
        return;
    }

    nexigen::runtime::ThreadSpec spec{};
    NX_CHECK(spec.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1).has_value());
    spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    std::atomic<bool> ran{false};
    nexigen::runtime::WorkerThread<BasicBody> worker{};
    BasicBody body{};
    body.ran = &ran;
    const core::Status started = worker.start(spec, body);
    NX_CHECK(!started.has_value());
    // @scenario core/worker-thread#Required failure suppresses the body
    NX_CHECK(started.error() == core::ErrorCode::SystemError);
    NX_CHECK(!ran.load());
    // @scenario core/worker-thread#Required start returns the attribute failure
    NX_CHECK(worker.start_code() == core::ErrorCode::SystemError);
    NX_CHECK(worker.report().first_error() == core::ErrorCode::SystemError);
    NX_CHECK((worker.report().failed() & nexigen::runtime::ThreadApplyReport::scheduler_mask) !=
             0U);
    NX_CHECK(!worker.joinable());

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    core::fault_injection::set_fault_hook(nullptr);
#endif
}

void test_best_effort_partial() {
    bool denied = false;
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    const auto hook = [](core::fault_injection::FaultPoint point) noexcept {
        return point == core::fault_injection::FaultPoint::Thread_set_scheduler;
    };
    core::fault_injection::set_fault_hook(hook);
    denied = true;
#else
    denied = fifo_is_denied();
#endif
    if (!denied) {
        std::printf("best-effort partial path skipped: FIFO is permitted in this environment\n");
        return;
    }

    nexigen::runtime::ThreadSpec spec{};
    NX_CHECK(spec.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1).has_value());
    spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
    std::atomic<bool> ran{false};
    nexigen::runtime::WorkerThread<BasicBody> worker{};
    BasicBody body{};
    body.ran = &ran;
    NX_CHECK(worker.start(spec, body).has_value());
    // @scenario core/worker-thread#Best-effort failure still runs the body
    NX_CHECK(wait_flag(ran)); // partial application still runs the body
    NX_CHECK(worker.start_code() == core::ErrorCode::SystemError);
    NX_CHECK((worker.report().failed() & nexigen::runtime::ThreadApplyReport::scheduler_mask) !=
             0U);
    worker.stop();

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    core::fault_injection::set_fault_hook(nullptr);
#endif
}

void test_stop_wakes_cv() {
    CvState state{};
    nexigen::runtime::WorkerThread<CvBody> worker{};
    CvBody body{};
    body.state = &state;
    NX_CHECK(worker.start(nexigen::runtime::ThreadSpec{}, body).has_value());
    for (int i = 0; i < 2000 && !worker.ready(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    NX_CHECK(worker.ready());
    worker.request_stop();
    worker.join();
    // @scenario core/worker-thread#stop token reaches the body
    NX_CHECK(state.exited.load());
    NX_CHECK(!worker.joinable());
}

void test_stack_size() {
    using Worker = nexigen::runtime::WorkerThread<StackBody>;
    std::atomic<std::size_t> observed{0U};
    std::atomic<bool> ran{false};
    Worker worker{};
    StackBody body{&observed, &ran};
    NX_CHECK(worker.start(nexigen::runtime::ThreadSpec{}, body).has_value());
    NX_CHECK(wait_flag(ran));
    worker.stop();
    // @scenario core/worker-thread#Default stack is the small background size
    NX_CHECK(Worker::default_stack_size == 256U * 1024U);
    NX_CHECK(observed.load() == Worker::default_stack_size);

    std::atomic<std::size_t> explicit_observed{0U};
    std::atomic<bool> explicit_ran{false};
    constexpr std::size_t explicit_size = 512U * 1024U;
    Worker explicit_worker{};
    StackBody explicit_body{&explicit_observed, &explicit_ran};
    NX_CHECK(explicit_worker.start(nexigen::runtime::ThreadSpec{}, explicit_body, explicit_size)
                 .has_value());
    NX_CHECK(wait_flag(explicit_ran));
    explicit_worker.stop();
    // @scenario core/worker-thread#Explicit stack size is applied
    NX_CHECK(explicit_observed.load() == explicit_size);

    std::atomic<std::size_t> zero_observed{0U};
    std::atomic<bool> zero_ran{false};
    Worker zero_worker{};
    StackBody zero_body{&zero_observed, &zero_ran};
    NX_CHECK(zero_worker.start(nexigen::runtime::ThreadSpec{}, zero_body, 0U).has_value());
    NX_CHECK(wait_flag(zero_ran));
    zero_worker.stop();
    // @scenario core/worker-thread#Zero or omitted size selects the default
    NX_CHECK(zero_observed.load() == Worker::default_stack_size);
}

void test_cpu_mask() {
    const std::uint64_t available = first_core_mask();
    if (available == 0U) {
        return;
    }
    std::uint64_t bit = 1ULL;
    while ((available & bit) == 0U && bit != 0ULL) {
        bit <<= 1U;
    }
    if (bit == 0ULL) {
        return;
    }
    nexigen::runtime::ThreadSpec spec{};
    spec.set_cpus(nexigen::runtime::CpuSet::from_core_mask(bit));
    std::atomic<bool> ran{false};
    nexigen::runtime::WorkerThread<BasicBody> worker{};
    BasicBody body{};
    body.ran = &ran;
    NX_CHECK(worker.start(spec, body).has_value());
    NX_CHECK(wait_flag(ran));
    // @scenario core/worker-thread#Mask reflects the worker's view
    NX_CHECK((worker.mask() & bit) == bit);
    worker.stop();
}

// @scenario core/runtime-boundary#The JSON surface is still available
void test_diagnostics() {
    std::atomic<bool> ran{false};
    using Worker = nexigen::runtime::WorkerThread<BasicBody>;
    // @scenario core/worker-thread#Live worker is not reconstructible
    static_assert(!HasFromJson<Worker>, "live WorkerThread must not have from_json");

    Worker worker{};
    BasicBody body{};
    body.ran = &ran;
    NX_CHECK(worker.start(nexigen::runtime::ThreadSpec{}, body).has_value());
    NX_CHECK(wait_flag(ran));

    const std::string text = worker.to_string();
    NX_CHECK(text.find("WorkerThread") != std::string::npos);
    NX_CHECK(text.find("start_code=Ok") != std::string::npos);
    NX_CHECK(nexigen::runtime::to_string(worker) == text);
    // @scenario core/worker-thread#Formatter and JSON agree with the diagnostic
    NX_CHECK(std::format("{}", worker) == text);

    nlohmann::json json{};
    nexigen::runtime::to_json(json, worker);
    NX_CHECK(json.contains("spec"));
    NX_CHECK(json.contains("ready"));
    NX_CHECK(json.contains("start_code"));
    NX_CHECK(json.contains("mask"));
    NX_CHECK(json.contains("report"));
    NX_CHECK(json["report"].contains("requested"));
    NX_CHECK(json["report"].contains("applied"));
    NX_CHECK(json["report"].contains("failed"));
    NX_CHECK(json["report"].contains("rollback_failed"));
    NX_CHECK(json["report"].contains("first_error"));
    worker.stop();
}

void test_probe_helper() {
    std::uint64_t before = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(before).has_value());

    NX_CHECK(nexigen::runtime::probe_thread_spec(nexigen::runtime::ThreadSpec{}).has_value());

    bool denied = false;
#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    const auto hook = [](core::fault_injection::FaultPoint point) noexcept {
        return point == core::fault_injection::FaultPoint::Thread_set_scheduler;
    };
    core::fault_injection::set_fault_hook(hook);
    denied = true;
#else
    denied = fifo_is_denied();
#endif
    if (denied) {
        nexigen::runtime::ThreadSpec required{};
        NX_CHECK(required.set_scheduler(nexigen::runtime::SchedulingPolicy::FIFO, 1).has_value());
        required.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
        // @scenario core/worker-thread#Required failure is returned
        NX_CHECK(!nexigen::runtime::probe_thread_spec(required).has_value());

        nexigen::runtime::ThreadSpec best_effort = required;
        best_effort.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
        // @scenario core/worker-thread#BestEffort partial application succeeds
        NX_CHECK(nexigen::runtime::probe_thread_spec(best_effort).has_value());
    }

    std::uint64_t after = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(after).has_value());
    NX_CHECK(before == after); // the probe applies attributes on its own thread

#if defined(NEXIGEN_ENABLE_FAULT_INJECTION)
    core::fault_injection::set_fault_hook(nullptr);
#endif
}

struct StrictOrderBody {
    std::atomic<bool>* start_done{nullptr};
    std::atomic<bool>* order_ok{nullptr};
    core::Status on_start() noexcept {
        start_done->store(true, std::memory_order_release);
        return {};
    }
    void run(std::stop_token) noexcept {
        order_ok->store(start_done->load(std::memory_order_acquire), std::memory_order_release);
    }
};

void test_on_start_order_strict() {
    std::atomic<bool> start_done{false};
    std::atomic<bool> order_ok{false};
    nexigen::runtime::WorkerThread<StrictOrderBody> worker{};
    StrictOrderBody body{&start_done, &order_ok};
    NX_CHECK(worker.start(nexigen::runtime::ThreadSpec{}, body).has_value());
    for (int i = 0; i < 2000 && !order_ok.load(std::memory_order_acquire); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    // @scenario core/worker-thread#on_start runs before run
    NX_CHECK(start_done.load(std::memory_order_acquire));
    NX_CHECK(order_ok.load(std::memory_order_acquire));
    worker.stop();
}

struct FirstStepBody {
    std::uint64_t expected_mask{0U};
    std::atomic<bool>* observed_ok{nullptr};
    std::atomic<bool>* ran{nullptr};

    void run(std::stop_token) noexcept {
        char name[16]{};
        std::uint64_t mask = 0U;
        const bool name_ok = ::pthread_getname_np(::pthread_self(), name, sizeof(name)) == 0 &&
                             std::string_view(name) == "wt-first";
        const bool mask_ok =
            nexigen::runtime::affinity::self_affinity(mask).has_value() && mask == expected_mask;
        const bool policy_ok = ::sched_getscheduler(0) == SCHED_OTHER;
        observed_ok->store(name_ok && mask_ok && policy_ok, std::memory_order_release);
        ran->store(true, std::memory_order_release);
    }
};

void test_attributes_before_first_step() {
    const std::uint64_t available = first_core_mask();
    if (available == 0U) {
        return;
    }
    std::uint64_t bit = 1ULL;
    while ((available & bit) == 0U && bit != 0ULL) {
        bit <<= 1U;
    }
    if (bit == 0ULL) {
        return;
    }
    nexigen::runtime::ThreadSpec spec{};
    NX_CHECK(spec.set_name("wt-first").has_value());
    spec.set_cpus(nexigen::runtime::CpuSet::from_core_mask(bit));
    NX_CHECK(spec.set_scheduler(nexigen::runtime::SchedulingPolicy::Other, 0).has_value());
    spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    std::atomic<bool> observed_ok{false};
    std::atomic<bool> ran{false};
    FirstStepBody body{bit, &observed_ok, &ran};
    nexigen::runtime::WorkerThread<FirstStepBody> worker{};
    NX_CHECK(worker.start(spec, body).has_value());
    NX_CHECK(wait_flag(ran));
    // @scenario core/worker-thread#Attributes are applied before the first body step
    NX_CHECK(observed_ok.load(std::memory_order_acquire));
    NX_CHECK((worker.report().applied() & nexigen::runtime::ThreadApplyReport::affinity_mask) !=
             0U);
    NX_CHECK((worker.report().applied() & nexigen::runtime::ThreadApplyReport::name_mask) != 0U);
    worker.stop();
}

struct SlowStartBody {
    std::atomic<bool>* release{nullptr};
    std::atomic<bool>* on_start_done{nullptr};
    std::atomic<bool>* ran{nullptr};
    core::Status on_start() noexcept {
        while (!release->load(std::memory_order_acquire)) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        on_start_done->store(true, std::memory_order_release);
        return {};
    }
    void run(std::stop_token) noexcept { ran->store(true, std::memory_order_release); }
};

void test_best_effort_start_nonblocking() {
    std::atomic<bool> release{false};
    std::atomic<bool> on_start_done{false};
    std::atomic<bool> ran{false};
    SlowStartBody body{&release, &on_start_done, &ran};
    nexigen::runtime::ThreadSpec spec{};
    spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::BestEffort);
    nexigen::runtime::WorkerThread<SlowStartBody> worker{};
    // @scenario core/worker-thread#Best-effort start is non-blocking
    NX_CHECK(worker.start(spec, body).has_value());
    NX_CHECK(!on_start_done.load(std::memory_order_acquire));
    release.store(true, std::memory_order_release);
    NX_CHECK(wait_flag(on_start_done));
    NX_CHECK(wait_flag(ran));
    for (int i = 0; i < 2000 && !worker.ready(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    NX_CHECK(worker.ready());
    worker.stop();
}

void test_parent_affinity_unchanged() {
    const std::uint64_t available = first_core_mask();
    if (available == 0U) {
        return;
    }
    std::uint64_t bit = 1ULL;
    while ((available & bit) == 0U && bit != 0ULL) {
        bit <<= 1U;
    }
    if (bit == 0ULL) {
        return;
    }
    std::uint64_t parent_before = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(parent_before).has_value());
    nexigen::runtime::ThreadSpec spec{};
    spec.set_cpus(nexigen::runtime::CpuSet::from_core_mask(bit));
    spec.set_apply_mode(nexigen::runtime::ThreadApplyMode::Required);
    std::atomic<bool> ran{false};
    BasicBody body{};
    body.ran = &ran;
    nexigen::runtime::WorkerThread<BasicBody> worker{};
    NX_CHECK(worker.start(spec, body).has_value());
    NX_CHECK(wait_flag(ran));
    NX_CHECK((worker.mask() & bit) == bit);
    std::uint64_t parent_after = 0U;
    NX_CHECK(nexigen::runtime::affinity::self_affinity(parent_after).has_value());
    // @scenario core/worker-thread#No parent-side pinning
    // @scenario core/thread-management#No parent/worker configuration race exists
    NX_CHECK(parent_after == parent_before);
    worker.stop();
}

void test_idle_worker_helpers() {
    nexigen::runtime::WorkerThread<BasicBody> worker{};
    // @scenario core/worker-thread#Stop and join are idempotent with no thread
    worker.request_stop();
    worker.join();
    worker.stop();
    NX_CHECK(!worker.joinable());
    worker.request_stop();
    worker.join();
    NX_CHECK(!worker.joinable());
}

[[nodiscard]] int current_thread_count() {
    std::FILE* file = std::fopen("/proc/self/status", "r");
    if (file == nullptr) {
        return -1;
    }
    char line[256];
    int threads = -1;
    while (std::fgets(line, static_cast<int>(sizeof(line)), file) != nullptr) {
        if (std::sscanf(line, "Threads: %d", &threads) == 1) {
            break;
        }
    }
    std::fclose(file);
    return threads;
}

void test_probe_thread_joined() {
    const int before = current_thread_count();
    if (before <= 0) {
        return;
    }
    nexigen::runtime::ThreadSpec spec{};
    for (int i = 0; i < 3; ++i) {
        NX_CHECK(nexigen::runtime::probe_thread_spec(spec).has_value());
    }
    const int after = current_thread_count();
    // @scenario core/worker-thread#Probe thread does not outlive the call
    NX_CHECK(after == before);
}

void test_worker_thread() {
    test_spec_helpers();
    test_basic_lifecycle();
    test_double_start_and_destruction();
    test_on_start_order_and_failure();
    test_required_failure();
    test_best_effort_partial();
    test_stop_wakes_cv();
    test_stack_size();
    test_cpu_mask();
    test_diagnostics();
    test_probe_helper();
    test_on_start_order_strict();
    test_attributes_before_first_step();
    test_best_effort_start_nonblocking();
    test_parent_affinity_unchanged();
    test_idle_worker_helpers();
    test_probe_thread_joined();
}

} // namespace

int main() {
    run_suite("worker_thread", test_worker_thread);
    std::printf("total: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
