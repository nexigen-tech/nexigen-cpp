// Split from metrics_test.cpp: bounded metric labels, identity labels and
// labelled provider creation/lookup (spec metrics/metric-labels, metric-provider).
#include "metrics_test_support.hpp"
#include "../support/metrics_config_drafts.hpp"

#include <array>
#include <string>

#include <nexigen/contracts/metric_labels.hpp>
#include <nexigen/metrics/metric_gap_reason.hpp>
#include <nexigen/metrics/metric_validity.hpp>

namespace {

using nexigen::contracts::MetricLabels;

MetricLabels make_labels(std::span<const MetricLabels::Entry> entries) {
    MetricLabels labels{};
    const Status built = MetricLabels::build(entries, labels);
    NX_CHECK(built.has_value());
    return labels;
}

void test_metric_labels_vocabulary() {
    // @scenario metrics/metric-labels#Empty labels are valid by default
    MetricLabels empty{};
    NX_CHECK(empty.count == 0U);
    NX_CHECK(empty.validate().has_value());
    NX_CHECK(empty.key(0).empty());
    NX_CHECK(empty.value(0).empty());

    // @scenario metrics/metric-labels#Bounds and canonical order are enforced
    const std::array<MetricLabels::Entry, 2> unsorted{{
        {"zone", "b"},
        {"cpu", "0"},
    }};
    MetricLabels canonical{};
    NX_CHECK(MetricLabels::build(unsorted, canonical).has_value());
    NX_CHECK(canonical.count == 2U);
    NX_CHECK(canonical.key(0) == "cpu" && canonical.value(0) == "0");
    NX_CHECK(canonical.key(1) == "zone" && canonical.value(1) == "b");
    NX_CHECK(canonical.validate().has_value());

    const std::array<MetricLabels::Entry, 2> duplicate{{
        {"cpu", "0"},
        {"cpu", "1"},
    }};
    MetricLabels previous = canonical;
    NX_CHECK(!MetricLabels::build(duplicate, previous).has_value());
    NX_CHECK(previous == canonical); // no partial write

    const std::array<MetricLabels::Entry, 1> empty_key{{{"", "v"}}};
    NX_CHECK(!MetricLabels::build(empty_key, previous).has_value());
    const std::string long_key(nexigen::contracts::max_metric_label_key_length + 1U, 'k');
    const std::array<MetricLabels::Entry, 1> overlong_key_value{{
        {std::string_view(long_key), "v"},
    }};
    NX_CHECK(!MetricLabels::build(overlong_key_value, previous).has_value());
    const std::string long_value(nexigen::contracts::max_metric_label_value_length + 1U, 'v');
    const std::array<MetricLabels::Entry, 1> overlong_value{{
        {"k", std::string_view(long_value)},
    }};
    NX_CHECK(!MetricLabels::build(overlong_value, previous).has_value());
    const std::array<MetricLabels::Entry, 1> empty_value{{{"k", ""}}};
    NX_CHECK(!MetricLabels::build(empty_value, previous).has_value());
    const std::array<MetricLabels::Entry, 1> bad_key{{{"1cpu", "0"}}};
    NX_CHECK(!MetricLabels::build(bad_key, previous).has_value());
    const std::array<MetricLabels::Entry, 1> bad_key_char{{{"cpu-x", "0"}}};
    NX_CHECK(!MetricLabels::build(bad_key_char, previous).has_value());

    for (const std::string_view reserved : nexigen::contracts::reserved_metric_label_keys) {
        NX_CHECK(nexigen::contracts::is_reserved_metric_label_key(reserved));
        const std::array<MetricLabels::Entry, 1> entry{{{reserved, "x"}}};
        NX_CHECK(!MetricLabels::build(entry, previous).has_value());
    }
    NX_CHECK(!nexigen::contracts::is_reserved_metric_label_key("cpu"));

    // Directly constructed labels must already be canonical to validate.
    MetricLabels manually_unsorted{};
    manually_unsorted.count = 2U;
    std::snprintf(manually_unsorted.keys[0], sizeof(manually_unsorted.keys[0]), "zone");
    std::snprintf(manually_unsorted.values[0], sizeof(manually_unsorted.values[0]), "b");
    std::snprintf(manually_unsorted.keys[1], sizeof(manually_unsorted.keys[1]), "cpu");
    std::snprintf(manually_unsorted.values[1], sizeof(manually_unsorted.values[1]), "0");
    NX_CHECK(!manually_unsorted.validate().has_value());
    manually_unsorted.count = static_cast<std::uint8_t>(nexigen::contracts::max_metric_labels + 1U);
    NX_CHECK(!manually_unsorted.validate().has_value());

    // Nine labels exceed the bounded table.
    const std::array<MetricLabels::Entry, 9> too_many{{
        {"l0", "v"},
        {"l1", "v"},
        {"l2", "v"},
        {"l3", "v"},
        {"l4", "v"},
        {"l5", "v"},
        {"l6", "v"},
        {"l7", "v"},
        {"l8", "v"},
    }};
    NX_CHECK(!MetricLabels::build(too_many, previous).has_value());

    // @scenario metrics/metric-labels#Labels round-trip through the conversion set
    NX_CHECK(canonical.to_string() == nexigen::contracts::to_string(canonical));
    NX_CHECK(std::format("{}", canonical) == canonical.to_string());
    NX_CHECK(canonical.to_string().find("cpu=0") != std::string::npos);
    const nlohmann::json encoded = canonical;
    NX_CHECK(encoded.is_array() && encoded.size() == 2U);
    NX_CHECK(encoded[0]["key"] == "cpu" && encoded[0]["value"] == "0");
    NX_CHECK(encoded[1]["key"] == "zone" && encoded[1]["value"] == "b");
    MetricLabels decoded{};
    nexigen::contracts::from_json(encoded, decoded);
    NX_CHECK(decoded == canonical);

    // @scenario metrics/metric-labels#Hostile labels JSON leaves the target unchanged
    MetricLabels hostile_target = canonical;
    nexigen::contracts::from_json(nlohmann::json(7), hostile_target);
    NX_CHECK(hostile_target == canonical);
    nexigen::contracts::from_json(nlohmann::json::object(), hostile_target);
    NX_CHECK(hostile_target == canonical);
    nexigen::contracts::from_json(
        nlohmann::json::array({nlohmann::json{{"key", 1}, {"value", "x"}}}), hostile_target);
    NX_CHECK(hostile_target == canonical);
    nexigen::contracts::from_json(
        nlohmann::json::array({nlohmann::json{{"key", "cpu"}, {"value", ""}}}), hostile_target);
    NX_CHECK(hostile_target == canonical);
    nlohmann::json too_many_json = nlohmann::json::array();
    for (int i = 0; i < 9; ++i) {
        too_many_json.push_back(nlohmann::json{{"key", "l" + std::to_string(i)}, {"value", "v"}});
    }
    nexigen::contracts::from_json(too_many_json, hostile_target);
    NX_CHECK(hostile_target == canonical);
    nexigen::contracts::from_json(
        nlohmann::json::array({nlohmann::json{{"key", "app"}, {"value", "x"}}}), hostile_target);
    NX_CHECK(hostile_target == canonical);
    nexigen::contracts::from_json(
        nlohmann::json::array({nlohmann::json{{"key", long_key}, {"value", "v"}}}), hostile_target);
    NX_CHECK(hostile_target == canonical);

    // Validity and gap-reason enum vocabulary.
    NX_CHECK(metrics::to_string(metrics::MetricValidity::Valid) == "Valid");
    NX_CHECK(metrics::to_string(metrics::MetricValidity::Gap) == "Gap");
    NX_CHECK(metrics::to_string(metrics::MetricValidity::Unavailable) == "Unavailable");
    metrics::MetricValidity validity = metrics::MetricValidity::Valid;
    NX_CHECK(metrics::from_string("Gap", validity));
    NX_CHECK(validity == metrics::MetricValidity::Gap);
    NX_CHECK(!metrics::from_string("gap", validity));
    NX_CHECK(validity == metrics::MetricValidity::Gap);
    NX_CHECK(std::format("{}", metrics::MetricValidity::Unavailable) == "Unavailable");
    {
        const nlohmann::json json = metrics::MetricValidity::Gap;
        NX_CHECK(json == "Gap");
        metrics::MetricValidity parsed = metrics::MetricValidity::Valid;
        metrics::from_json(json, parsed);
        NX_CHECK(parsed == metrics::MetricValidity::Gap);
        metrics::from_json(nlohmann::json(5), parsed);
        NX_CHECK(parsed == metrics::MetricValidity::Gap);
    }
    NX_CHECK(metrics::to_string(metrics::MetricGapReason::CounterReset) == "CounterReset");
    NX_CHECK(metrics::to_string(metrics::MetricGapReason::InternalError) == "InternalError");
    metrics::MetricGapReason reason = metrics::MetricGapReason::None;
    NX_CHECK(metrics::from_string("BufferOverflow", reason));
    NX_CHECK(reason == metrics::MetricGapReason::BufferOverflow);
    NX_CHECK(!metrics::from_string("overflow", reason));
    NX_CHECK(reason == metrics::MetricGapReason::BufferOverflow);
    NX_CHECK(std::format("{}", metrics::MetricGapReason::Resync) == "Resync");
    {
        const nlohmann::json json = metrics::MetricGapReason::CounterReset;
        NX_CHECK(json == "CounterReset");
        metrics::MetricGapReason parsed = metrics::MetricGapReason::None;
        metrics::from_json(json, parsed);
        NX_CHECK(parsed == metrics::MetricGapReason::CounterReset);
        metrics::from_json(nlohmann::json("garbage"), parsed);
        NX_CHECK(parsed == metrics::MetricGapReason::CounterReset);
    }
}

void test_identity_labels_and_harvest() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("engine", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const std::array<MetricLabels::Entry, 2> entries{{
        {"zone", "b"},
        {"cpu", "0"},
    }};
    const MetricLabels labels = make_labels(entries);

    // @scenario metrics/metric-labels#Harvest preserves identity labels
    const auto gauge =
        (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("temp", "C", labels);
    NX_CHECK(gauge.has_value());
    if (!gauge) {
        return;
    }
    (*gauge)->set(42);
    const metrics::MetricRecord snapshot = (*gauge)->snapshot();
    NX_CHECK(snapshot.identity.labels == labels);
    NX_CHECK(snapshot.identity.labels.key(0) == "cpu");
    NX_CHECK(snapshot.identity.labels.value(0) == "0");
    NX_CHECK(snapshot.identity.labels.key(1) == "zone");

    // @scenario metrics/metric-labels#Identity JSON round-trips labels
    metrics::MetricIdentity identity{};
    std::snprintf(identity.meter_name, sizeof(identity.meter_name), "meter");
    std::snprintf(identity.meter_version, sizeof(identity.meter_version), "1.0");
    std::snprintf(identity.metric_name, sizeof(identity.metric_name), "metric");
    std::snprintf(identity.unit, sizeof(identity.unit), "ns");
    identity.labels = labels;
    const nlohmann::json identity_json = identity;
    NX_CHECK(identity_json.contains("labels"));
    NX_CHECK(identity_json["labels"].is_array() && identity_json["labels"].size() == 2U);
    metrics::MetricIdentity identity_back{};
    metrics::from_json(identity_json, identity_back);
    NX_CHECK(metrics::detail::view_name(identity_back.meter_name) == "meter");
    NX_CHECK(metrics::detail::view_name(identity_back.metric_name) == "metric");
    NX_CHECK(metrics::detail::view_name(identity_back.unit) == "ns");
    NX_CHECK(identity_back.labels == labels);
    NX_CHECK(metrics::to_string(identity) == identity.to_string());
    NX_CHECK(std::format("{}", identity) == identity.to_string());
    NX_CHECK(identity.to_string().find("cpu=0") != std::string::npos);
    const metrics::MetricIdentity kept_before = identity_back;
    nlohmann::json hostile = identity_json;
    hostile["labels"] = nlohmann::json(7);
    metrics::from_json(hostile, identity_back);
    NX_CHECK(identity_back.labels == kept_before.labels);
    hostile["labels"] = nlohmann::json::array({nlohmann::json{{"key", ""}, {"value", "x"}}});
    metrics::from_json(hostile, identity_back);
    NX_CHECK(identity_back.labels == kept_before.labels);
}

void test_provider_labelled_creation_and_lookup() {
    metrics::NullMetricSink sink;
    metrics::MetricProviderDraft config{};
    config.collect_interval = std::chrono::nanoseconds{0};
    config.capacity.max_gauges = 4;
    metrics::MetricProvider provider{config, sink};
    const Result<metrics::Meter*> meter = provider.get_meter("host", "1.0");
    NX_CHECK(meter.has_value());
    if (!meter) {
        return;
    }
    const std::array<MetricLabels::Entry, 1> cpu0{{{"cpu", "0"}}};
    const std::array<MetricLabels::Entry, 1> cpu1{{{"cpu", "1"}}};
    const MetricLabels labels0 = make_labels(cpu0);
    const MetricLabels labels1 = make_labels(cpu1);

    // @scenario metrics/metric-provider#Labels distinguish otherwise identical metrics
    const auto g0 =
        (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("load", "1", labels0);
    const auto g1 =
        (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("load", "1", labels1);
    NX_CHECK(g0.has_value() && g1.has_value());
    if (!g0 || !g1) {
        return;
    }
    (*g0)->set(10);
    (*g1)->set(20);
    NX_CHECK((*g0)->snapshot().identity.labels == labels0);
    NX_CHECK((*g1)->snapshot().identity.labels == labels1);

    // @scenario metrics/metric-provider#Same name and labels still conflict
    const auto duplicate =
        (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("load", "1", labels0);
    NX_CHECK(!duplicate.has_value());
    NX_CHECK(duplicate.error() == ErrorCode::InvalidArgument);
    NX_CHECK((*g0)->read() == 10);

    // @scenario metrics/metric-provider#Labels-aware lookup finds the exact series
    const std::size_t armed = g_alloc_used;
    const auto found0 = provider.find_metric("load", labels0);
    const auto found1 = provider.find_metric("load", labels1);
    const auto missing = provider.find_metric("load", MetricLabels{});
    NX_CHECK(g_alloc_used == armed);
    NX_CHECK(found0.has_value() && found1.has_value() && !missing.has_value());
    if (found0.has_value()) {
        NX_CHECK(found0->scalar_value().gauge_int == 10);
        NX_CHECK(found0->identity.labels == labels0);
    }
    if (found1.has_value()) {
        NX_CHECK(found1->scalar_value().gauge_int == 20);
        NX_CHECK(found1->identity.labels == labels1);
    }

    // Invalid labels are rejected before a slot is consumed.
    MetricLabels invalid{};
    invalid.count = 1U;
    std::snprintf(invalid.keys[0], sizeof(invalid.keys[0]), "app");
    std::snprintf(invalid.values[0], sizeof(invalid.values[0]), "x");
    const auto rejected =
        (*meter)->create_gauge<std::int64_t, ST, Readable, Cumulative>("bad", "1", invalid);
    NX_CHECK(!rejected.has_value());
    NX_CHECK(rejected.error() == ErrorCode::InvalidArgument);
}

void test_metric_labels() {
    test_metric_labels_vocabulary();
    test_identity_labels_and_harvest();
    test_provider_labelled_creation_and_lookup();
}

} // namespace

void suite_metric_labels() {
    run_suite("metric_labels", test_metric_labels);
}
