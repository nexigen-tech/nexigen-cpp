// nexigen latency benchmark — sampling and percentile statistics.
//
// Every measured loop stores into a buffer sized before the loop; percentiles
// are computed from a sorted copy after the measured window, so no allocation,
// sort or division happens on the measured path (change latency-baseline,
// design D4/D5). The reported value is the median across repeats.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace nexigen::latency {

/// @brief Preallocated sample store for one measured repeat.
class SampleBuffer {
public:
    /// @brief Reserve `capacity` samples; the measured loop only indexes them.
    explicit SampleBuffer(std::size_t capacity) : samples_(capacity, 0) {}

    /// @brief Writable storage for the measured loop.
    [[nodiscard]] std::uint64_t* data() noexcept { return samples_.data(); }

    /// @brief Immutable view for the statistics pass.
    [[nodiscard]] std::span<const std::uint64_t> view() const noexcept { return samples_; }

    /// @brief Number of stored samples.
    [[nodiscard]] std::size_t size() const noexcept { return samples_.size(); }

private:
    std::vector<std::uint64_t> samples_;
};

/// @brief Nearest-rank percentile from a sorted copy of `samples`.
///
/// The index is `ceil(fraction * n) - 1`, clamped to `[0, n - 1]`, which is the
/// hand-computable rule the gate test asserts (p50 of 1..10 is 5, p99 of 1..1000
/// is 990, p99.9 of 1..10 000 is 9 990).
///
/// @param samples Unsorted samples; the caller's order is preserved.
/// @param fraction Percentile in `[0, 1]`.
/// @return The sample at the nearest rank, or 0 for an empty input.
[[nodiscard]] inline std::uint64_t percentile(std::span<const std::uint64_t> samples,
                                              double fraction) {
    if (samples.empty()) {
        return 0;
    }
    std::vector<std::uint64_t> ordered(samples.begin(), samples.end());
    std::sort(ordered.begin(), ordered.end());
    const double scaled = std::ceil(fraction * static_cast<double>(ordered.size()));
    std::size_t index = scaled <= 0.0 ? 0 : static_cast<std::size_t>(scaled) - 1U;
    if (index >= ordered.size()) {
        index = ordered.size() - 1U;
    }
    return ordered[index];
}

/// @brief Median across repeats.
///
/// The repeat count is odd in the harness (five); for an even count this
/// returns the lower median, which keeps the result an integer sample.
///
/// @param values Per-repeat values.
/// @return The median, or 0 for an empty input.
[[nodiscard]] inline std::uint64_t median_of_repeats(std::span<const std::uint64_t> values) {
    if (values.empty()) {
        return 0;
    }
    std::vector<std::uint64_t> ordered(values.begin(), values.end());
    std::sort(ordered.begin(), ordered.end());
    return ordered[ordered.size() / 2U];
}

} // namespace nexigen::latency
