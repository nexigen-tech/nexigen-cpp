// nexigen latency benchmark — statistics self-test.
//
// Hand-computed expectations for the nearest-rank rule and the median of
// repeats (change latency-baseline, task 1.3).
#include <cstdint>
#include <cstdio>
#include <vector>

#include "../stats.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

void check_known_vector() {
    std::vector<std::uint64_t> samples(10'000);
    for (std::size_t index = 0; index < samples.size(); ++index) {
        samples[index] = static_cast<std::uint64_t>(index) + 1U;
    }
    const std::vector<std::uint64_t> original = samples;
    NX_CHECK(nexigen::latency::percentile(samples, 0.50) == 5'000U);
    NX_CHECK(nexigen::latency::percentile(samples, 0.99) == 9'900U);
    NX_CHECK(nexigen::latency::percentile(samples, 0.999) == 9'990U);
    NX_CHECK(nexigen::latency::percentile(samples, 1.0) == 10'000U);
    NX_CHECK(nexigen::latency::percentile(samples, 0.0) == 1U);
    NX_CHECK(samples == original); // the caller's order is preserved
}

void check_small_vector() {
    const std::vector<std::uint64_t> samples{10U, 20U, 30U, 40U};
    NX_CHECK(nexigen::latency::percentile(samples, 0.50) == 20U);
    NX_CHECK(nexigen::latency::percentile(samples, 0.99) == 40U);
}

void check_unsorted_vector() {
    const std::vector<std::uint64_t> samples{90U, 10U, 70U, 30U, 50U};
    NX_CHECK(nexigen::latency::percentile(samples, 0.50) == 50U);
    NX_CHECK(nexigen::latency::percentile(samples, 0.99) == 90U);
}

void check_medians() {
    const std::vector<std::uint64_t> odd{9U, 1U, 5U, 3U, 7U};
    const std::vector<std::uint64_t> even{4U, 1U, 3U, 2U};
    const std::vector<std::uint64_t> empty{};
    NX_CHECK(nexigen::latency::median_of_repeats(odd) == 5U);
    NX_CHECK(nexigen::latency::median_of_repeats(even) == 3U);
    NX_CHECK(nexigen::latency::median_of_repeats(empty) == 0U);
    NX_CHECK(nexigen::latency::percentile(empty, 0.5) == 0U);
}

void check_buffer() {
    nexigen::latency::SampleBuffer buffer(8U);
    NX_CHECK(buffer.size() == 8U);
    for (std::size_t index = 0; index < buffer.size(); ++index) {
        buffer.data()[index] = static_cast<std::uint64_t>(index) + 1U;
    }
    NX_CHECK(nexigen::latency::percentile(buffer.view(), 0.5) == 4U);
}

} // namespace

int main() {
    check_known_vector();
    check_small_vector();
    check_unsorted_vector();
    check_medians();
    check_buffer();
    std::printf("latency stats: %d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures;
}
