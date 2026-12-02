#include <nexigen/canopen/heartbeat_timeout.hpp>

namespace nexigen::canopen {

std::uint64_t heartbeat_timeout_ns(const EdsDictionary& dictionary) noexcept {
    const EdsObject* producer = dictionary.find(0x1017U, 0U);
    if (producer != nullptr && producer->has_default && producer->default_value.valid &&
        producer->default_value.value > 0U) {
        return static_cast<std::uint64_t>(producer->default_value.value) * 1'000'000ULL * 3ULL;
    }
    return 3'000'000'000ULL;
}

} // namespace nexigen::canopen
