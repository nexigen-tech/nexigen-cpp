// Split from metrics_test.cpp: nexigen::metrics policy enums.
#include <type_traits>
#include <bit>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "metrics_test_support.hpp"

// @scenario metrics/policy-enums#Concurrency policy is available from core and metrics
static_assert(std::is_same_v<nexigen::core::ConcurrencyPolicy, nexigen::metrics::ConcurrencyPolicy>,
              "metrics must re-export the core concurrency policy");
static_assert(nexigen::core::to_string(nexigen::core::ConcurrencyPolicy::MultiThreaded) ==
              "MultiThreaded");
// @scenario metrics/policy-enums#Enums are distinct and byte-sized
static_assert(!std::is_same_v<nexigen::metrics::ConcurrencyPolicy, nexigen::metrics::AccessPolicy>);
static_assert(!std::is_same_v<nexigen::metrics::AccessPolicy, nexigen::metrics::ResetPolicy>);
static_assert(!std::is_same_v<nexigen::metrics::ResetPolicy, nexigen::metrics::MetricKind>);
static_assert(std::is_same_v<std::underlying_type_t<nexigen::metrics::MetricKind>, std::uint8_t>);
constexpr bool core_concurrency_parse() {
    nexigen::core::ConcurrencyPolicy value = nexigen::core::ConcurrencyPolicy::MultiThreaded;
    return nexigen::core::from_string("SingleThreaded", value) &&
           value == nexigen::core::ConcurrencyPolicy::SingleThreaded;
}
static_assert(core_concurrency_parse());

namespace {

void test_policy_names() {
    using metrics::AccessPolicy;
    using metrics::ConcurrencyPolicy;
    using metrics::MetricKind;
    using metrics::ResetPolicy;

    NX_CHECK(metrics::to_string(ConcurrencyPolicy::SingleThreaded) == "SingleThreaded");
    NX_CHECK(metrics::to_string(ConcurrencyPolicy::MultiThreaded) == "MultiThreaded");
    NX_CHECK(metrics::to_string(AccessPolicy::Readable) == "Readable");
    NX_CHECK(metrics::to_string(AccessPolicy::WriteOnly) == "WriteOnly");
    NX_CHECK(metrics::to_string(ResetPolicy::Cumulative) == "Cumulative");
    NX_CHECK(metrics::to_string(ResetPolicy::ResetOnRead) == "ResetOnRead");
    NX_CHECK(metrics::to_string(MetricKind::Counter) == "Counter");
    NX_CHECK(metrics::to_string(MetricKind::Gauge) == "Gauge");
    NX_CHECK(metrics::to_string(MetricKind::DescriptiveStatistics) == "DescriptiveStatistics");
    NX_CHECK(metrics::to_string(MetricKind::ExplicitHistogram) == "ExplicitHistogram");
    NX_CHECK(metrics::to_string(MetricKind::ExponentialHistogram) == "ExponentialHistogram");
    NX_CHECK(metrics::to_string(MetricKind::State) == "State");
    NX_CHECK(metrics::to_string(MetricKind::ObservableCounter) == "ObservableCounter");
    // @scenario metrics/policy-enums#Enumerator sets are complete
    static_assert(static_cast<std::uint8_t>(MetricKind::Counter) == 0U);
    static_assert(static_cast<std::uint8_t>(MetricKind::ObservableCounter) == 6U);
    static_assert(metrics::metric_kind_count == 7U);

    // @scenario metrics/policy-enums#ConcurrencyPolicy name mapping
    // @scenario metrics/policy-enums#AccessPolicy name mapping
    // @scenario metrics/policy-enums#ResetPolicy name mapping
    // @scenario metrics/policy-enums#MetricKind name mapping
    // Garbage-cast values render as "Unknown" and never throw.
    // @scenario metrics/policy-enums#Unknown values render safely
    NX_CHECK(metrics::to_string(std::bit_cast<ConcurrencyPolicy>(
                 static_cast<std::underlying_type_t<ConcurrencyPolicy>>(200))) == "Unknown");
    NX_CHECK(metrics::to_string(std::bit_cast<AccessPolicy>(
                 static_cast<std::underlying_type_t<AccessPolicy>>(200))) == "Unknown");
    NX_CHECK(metrics::to_string(std::bit_cast<ResetPolicy>(
                 static_cast<std::underlying_type_t<ResetPolicy>>(200))) == "Unknown");
    NX_CHECK(metrics::to_string(std::bit_cast<MetricKind>(
                 static_cast<std::underlying_type_t<MetricKind>>(200))) == "Unknown");

    // from_string accepts only the canonical spelling and leaves the output
    // untouched otherwise.
    ConcurrencyPolicy concurrency = ConcurrencyPolicy::SingleThreaded;
    NX_CHECK(metrics::from_string("MultiThreaded", concurrency));
    NX_CHECK(concurrency == ConcurrencyPolicy::MultiThreaded);
    NX_CHECK(!metrics::from_string("singlethreaded", concurrency));
    NX_CHECK(concurrency == ConcurrencyPolicy::MultiThreaded);
    NX_CHECK(!metrics::from_string("", concurrency));
    NX_CHECK(concurrency == ConcurrencyPolicy::MultiThreaded);

    AccessPolicy access = AccessPolicy::Readable;
    NX_CHECK(metrics::from_string("WriteOnly", access));
    NX_CHECK(access == AccessPolicy::WriteOnly);
    NX_CHECK(!metrics::from_string("Unknown", access));
    NX_CHECK(access == AccessPolicy::WriteOnly);

    ResetPolicy reset = ResetPolicy::Cumulative;
    NX_CHECK(metrics::from_string("ResetOnRead", reset));
    NX_CHECK(reset == ResetPolicy::ResetOnRead);
    NX_CHECK(!metrics::from_string("resetonread", reset));
    NX_CHECK(reset == ResetPolicy::ResetOnRead);

    MetricKind kind = MetricKind::Counter;
    NX_CHECK(metrics::from_string("ExponentialHistogram", kind));
    NX_CHECK(kind == MetricKind::ExponentialHistogram);
    NX_CHECK(!metrics::from_string("exponential", kind));
    NX_CHECK(kind == MetricKind::ExponentialHistogram);
    NX_CHECK(metrics::from_string("State", kind));
    NX_CHECK(kind == MetricKind::State);
    NX_CHECK(!metrics::from_string("state", kind));
    NX_CHECK(kind == MetricKind::State);
    NX_CHECK(metrics::from_string("ObservableCounter", kind));
    NX_CHECK(kind == MetricKind::ObservableCounter);
    NX_CHECK(!metrics::from_string("observablecounter", kind));
    NX_CHECK(kind == MetricKind::ObservableCounter);

    // Compile-time checks: the enums are byte-sized and constexpr usable.
    static_assert(sizeof(ConcurrencyPolicy) == 1);
    static_assert(sizeof(AccessPolicy) == 1);
    static_assert(sizeof(ResetPolicy) == 1);
    static_assert(sizeof(MetricKind) == 1);
    static_assert(metrics::to_string(ConcurrencyPolicy::MultiThreaded) == "MultiThreaded");
}

void test_policy_json() {
    using metrics::AccessPolicy;
    using metrics::ConcurrencyPolicy;
    using metrics::MetricKind;
    using metrics::ResetPolicy;

    nlohmann::json j = metrics::ConcurrencyPolicy::MultiThreaded;
    NX_CHECK(j.is_string());
    NX_CHECK(j.get<std::string>() == "MultiThreaded");
    ConcurrencyPolicy concurrency = ConcurrencyPolicy::SingleThreaded;
    metrics::from_json(j, concurrency);
    // @scenario metrics/policy-enums#Policy JSON round-trips
    NX_CHECK(concurrency == ConcurrencyPolicy::MultiThreaded);

    j = metrics::AccessPolicy::WriteOnly;
    AccessPolicy access = AccessPolicy::Readable;
    metrics::from_json(j, access);
    NX_CHECK(access == AccessPolicy::WriteOnly);

    j = metrics::ResetPolicy::ResetOnRead;
    ResetPolicy reset = ResetPolicy::Cumulative;
    metrics::from_json(j, reset);
    NX_CHECK(reset == ResetPolicy::ResetOnRead);

    j = metrics::MetricKind::ExponentialHistogram;
    MetricKind kind = MetricKind::Counter;
    metrics::from_json(j, kind);
    NX_CHECK(kind == MetricKind::ExponentialHistogram);

    // Malformed input never aborts and never changes the value.
    const nlohmann::json number = 42;
    metrics::from_json(number, concurrency);
    // @scenario metrics/policy-enums#Invalid JSON is rejected without aborting
    NX_CHECK(concurrency == ConcurrencyPolicy::MultiThreaded);
    const nlohmann::json object = nlohmann::json{{"a", 1}};
    metrics::from_json(object, access);
    NX_CHECK(access == AccessPolicy::WriteOnly);
    const nlohmann::json array = nlohmann::json::array();
    metrics::from_json(array, reset);
    NX_CHECK(reset == ResetPolicy::ResetOnRead);
    const nlohmann::json null_value = nullptr;
    metrics::from_json(null_value, kind);
    NX_CHECK(kind == MetricKind::ExponentialHistogram);
    const nlohmann::json unknown = "nonsense";
    metrics::from_json(unknown, kind);
    NX_CHECK(kind == MetricKind::ExponentialHistogram);

    // The new State and ObservableCounter enumerators round-trip through JSON.
    j = metrics::MetricKind::State;
    metrics::from_json(j, kind);
    NX_CHECK(kind == MetricKind::State);
    j = metrics::MetricKind::ObservableCounter;
    metrics::from_json(j, kind);
    NX_CHECK(kind == MetricKind::ObservableCounter);
}

void test_policy_format() {
    // @scenario metrics/policy-enums#Policy enums format by canonical name
    NX_CHECK(std::format("{}", metrics::ConcurrencyPolicy::SingleThreaded) == "SingleThreaded");
    NX_CHECK(std::format("{}", metrics::AccessPolicy::Readable) == "Readable");
    NX_CHECK(std::format("{}", metrics::ResetPolicy::Cumulative) == "Cumulative");
    NX_CHECK(std::format("{}", metrics::MetricKind::DescriptiveStatistics) ==
             "DescriptiveStatistics");
    NX_CHECK(std::format("{}", metrics::MetricKind::State) == "State");
    NX_CHECK(std::format("{}", metrics::MetricKind::ObservableCounter) == "ObservableCounter");
    // Width and alignment pass through to the string-view formatter.
    // @scenario metrics/policy-enums#Width and alignment are honored
    NX_CHECK(std::format("{:>20}", metrics::AccessPolicy::WriteOnly) ==
             std::string(11, ' ') + "WriteOnly");
}

void test_policy_hot_path_source_contract() {
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    const auto read_file = [&](const char* relative) {
        std::ifstream input{root / relative, std::ios::binary};
        return std::string{std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    };
    const char* const hot_headers[] = {
        "include/nexigen/metrics/metric_provider.hpp",
        "include/nexigen/metrics/metric_snapshot.hpp",
        "include/nexigen/metrics/counter.hpp",
        "include/nexigen/metrics/gauge.hpp",
        "include/nexigen/metrics/descriptive_statistics.hpp",
        "include/nexigen/metrics/explicit_histogram.hpp",
        "include/nexigen/metrics/exponential_histogram.hpp",
        "include/nexigen/metrics/state_gauge.hpp",
        "include/nexigen/metrics/observable_counter.hpp",
    };
    for (const char* relative : hot_headers) {
        const std::string source = read_file(relative);
        // @scenario metrics/policy-enums#Serialization stays off the hot path
        NX_CHECK(source.find("snapshot_format") == std::string::npos);
        NX_CHECK(source.find("nlohmann/json.hpp") == std::string::npos);
        // @scenario metrics/policy-enums#Formatting remains cold path
        NX_CHECK(source.find("std::format(") == std::string::npos);
    }
}

// --- concepts (spec metrics/metric-concepts).

} // namespace

void suite_policy_names() {
    run_suite("policy_names", test_policy_names);
}

void suite_policy_json() {
    run_suite("policy_json", test_policy_json);
}

void suite_policy_format() {
    run_suite("policy_format", test_policy_format);
    run_suite("policy_hot_path_source", test_policy_hot_path_source_contract);
}
