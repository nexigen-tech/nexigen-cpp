// nexigen-canview presentation tests that stay with the viewer after the
// CANopen decoders moved into `nexigen::canopen::decode` (change
// canopen-decoders, task 4.1): the sparse summary journal, the viewer stats and
// the session EDS binding record.
#include <cstdint>
#include <string>

#include <nlohmann/json.hpp>

#include "can_open_stats.hpp"
#include "co_summary_ring.hpp"
#include "session_record.hpp"
#include "suite.hpp"
#include "support/check.hpp"

namespace {

namespace canview = nexigen::canview;

void test_summary_ring() {
    canview::CoSummaryRing ring;
    canview::CoSummaryEntry entry{};
    entry.index = 0x2000U;
    entry.subindex = 1U;
    entry.kind = canview::CoSummaryEntry::completed_write;
    entry.size = 4U;
    ring.append(10U, entry);
    ring.append(11U, entry);
    NX_CHECK(ring.size() == 2U);
    const auto* found = ring.find(10U);
    NX_CHECK(found != nullptr);
    if (found != nullptr) {
        NX_CHECK(found->index == 0x2000U);
        NX_CHECK(found->size == 4U);
        NX_CHECK(found->kind == canview::CoSummaryEntry::completed_write);
    }
    NX_CHECK(ring.find(9U) == nullptr);
    NX_CHECK(ring.find(12U) == nullptr);
    ring.clear();
    NX_CHECK(ring.size() == 0U && ring.find(10U) == nullptr);

    for (std::uint64_t seq = 0U; seq < canview::CoSummaryRing::capacity + 8U; ++seq) {
        canview::CoSummaryEntry item{};
        item.index = static_cast<std::uint16_t>(seq & 0xFFFFU);
        ring.append(seq, item);
    }
    NX_CHECK(ring.size() == canview::CoSummaryRing::capacity);
    NX_CHECK(ring.find(7U) == nullptr);
    NX_CHECK(ring.find(8U) != nullptr);
    NX_CHECK(ring.find(canview::CoSummaryRing::capacity + 7U) != nullptr);
}

void test_can_open_stats() {
    canview::CanOpenStats stats;
    NX_CHECK(stats.frames() == 0U);
    stats.record_frame();
    stats.record_config_change();
    stats.record_completed_write();
    NX_CHECK(stats.frames() == 1U);
    NX_CHECK(stats.config_changes() == 1U);
    NX_CHECK(stats.completed_writes() == 1U);
    NX_CHECK(!stats.to_string().empty());
}

void test_session_eds_binding() {
    canview::SessionEdsBinding session_binding{};
    session_binding.channel_id = 1U;
    session_binding.node_id = 2U;
    session_binding.path = "drive.eds";
    const nlohmann::json session_json = session_binding;
    canview::SessionEdsBinding session_back{};
    canview::from_json(session_json, session_back);
    NX_CHECK(session_back.path == "drive.eds");
    NX_CHECK(session_back.node_id == 2U);
}

} // namespace

namespace canview_test {

void run_canopen_presentation_tests() {
    test_summary_ring();
    test_can_open_stats();
    test_session_eds_binding();
}

} // namespace canview_test
