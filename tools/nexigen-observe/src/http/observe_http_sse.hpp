// nexigen::observe — private SSE formatting, queue drain and heartbeat decisions.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "nexigen/observe/sse_event_type.hpp"
#include "nexigen/observe/sse_queue.hpp"
#include "observe_http_router.hpp"

namespace nexigen::observe {
class LiveModel;
}

namespace nexigen::observe::detail {

std::string format_sse(std::uint64_t cursor, SseEventType type, const nlohmann::json& payload);
nlohmann::json event_payload(const LiveModel& model, nlohmann::json payload);
bool queue_text(SseClientQueue& queue, bool& close_after_write, std::uint32_t kind,
                std::string text);
void append_chunk(std::string& out, SseClientQueue& queue, std::string_view text);
void drain_sse_queue(SseClientQueue& queue, std::string& out, std::uint64_t& sse_cursor,
                     std::uint64_t& client_sse_cursor, const LiveModel& model);
void send_sse_event(SseClientQueue& queue, bool& close_after_write, std::uint64_t& sse_cursor,
                    std::uint64_t& client_sse_cursor, std::uint64_t& delivered_cursor,
                    SseEventType type, nlohmann::json payload, const LiveModel& model);
bool heartbeat_due(std::uint64_t now_ms, std::uint64_t last_write_ms,
                   std::uint64_t heartbeat_interval_ms, std::size_t output_size) noexcept;
void append_heartbeat(std::string& out, SseClientQueue& queue);
DispatchResult make_sse_initial(const HeaderList& headers, std::uint64_t sse_cursor,
                                std::uint64_t& cursor_out, std::uint64_t& observe_seq_out);

} // namespace nexigen::observe::detail
