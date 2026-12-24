// Shared status-snapshot helpers for COM-gated Application runtime tests.
#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string_view>

#include <nexigen/com/field/field.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>

namespace nexigen::app::test_support {

[[nodiscard]] inline std::uint64_t raw_mono_now_ns() {
    ::timespec ts{};
    if (::clock_gettime(CLOCK_MONOTONIC_RAW, &ts) != 0) {
        return 0U;
    }
    return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ULL +
           static_cast<std::uint64_t>(ts.tv_nsec);
}

[[nodiscard]] inline nexigen::contracts::SmStatusSnapshot group_snapshot(std::string_view group,
                                                                         std::string_view state) {
    nexigen::contracts::SmStatusSnapshot snapshot{};
    snapshot.version = nexigen::contracts::kSmStatusVersion;
    snapshot.group_count = 1U;
    snapshot.heartbeat_seq = 1U;
    snapshot.mono_ns = raw_mono_now_ns();
    snapshot.groups[0].set_name(group);
    snapshot.groups[0].set_state(state);
    snapshot.groups[0].last_change_mono_ns = snapshot.mono_ns;
    return snapshot;
}

inline void set_group_state(nexigen::com::Field<nexigen::contracts::SmStatusSnapshot>& field,
                            std::string_view group, std::string_view state) {
    auto snapshot = field.get();
    snapshot.mono_ns = raw_mono_now_ns();
    snapshot.heartbeat_seq += 1U;
    bool found = false;
    for (std::size_t i = 0; i < snapshot.group_count && i < nexigen::contracts::kSmStatusMaxGroups;
         ++i) {
        if (snapshot.groups[i].name_text() == group) {
            snapshot.groups[i].set_state(state);
            snapshot.groups[i].last_change_mono_ns = snapshot.mono_ns;
            found = true;
            break;
        }
    }
    if (!found && snapshot.group_count < nexigen::contracts::kSmStatusMaxGroups) {
        auto& row = snapshot.groups[snapshot.group_count++];
        row.set_name(group);
        row.set_state(state);
        row.last_change_mono_ns = snapshot.mono_ns;
    }
    static_cast<void>(field.set(snapshot));
}

[[nodiscard]] inline std::optional<nexigen::com::Field<nexigen::contracts::SmStatusSnapshot>>
make_group_state_field(std::string_view group) {
    auto node = nexigen::com::Node::create();
    if (!node) {
        return std::nullopt;
    }
    auto name = nexigen::com::ServiceName::create("Nexigen/SM/Status");
    if (!name) {
        return std::nullopt;
    }
    auto field = nexigen::com::Field<nexigen::contracts::SmStatusSnapshot>::create(
        *node, *name, group_snapshot(group, "Off"));
    if (!field) {
        return std::nullopt;
    }
    return std::optional<nexigen::com::Field<nexigen::contracts::SmStatusSnapshot>>{
        std::move(*field)};
}

} // namespace nexigen::app::test_support
