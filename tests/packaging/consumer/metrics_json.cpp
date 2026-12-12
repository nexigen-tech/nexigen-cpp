// Packaging smoke test (change json-out-of-line-wave-2): the metrics
// vocabulary JSON pair is declared by the installed header and defined in the
// installed metrics archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/metrics/metric_kind.hpp>

int main() {
    using nexigen::metrics::MetricKind;

    nlohmann::json encoded;
    to_json(encoded, MetricKind::Gauge);
    if (!encoded.is_string() || encoded.get<std::string>() != "Gauge") {
        std::fputs("metrics to_json mismatch\n", stderr);
        return 1;
    }

    MetricKind back = MetricKind::Counter;
    from_json(encoded, back);
    if (back != MetricKind::Gauge) {
        std::fputs("metrics from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != MetricKind::Gauge) {
        std::fputs("metrics hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed metrics JSON consumer: ok\n");
    return 0;
}
