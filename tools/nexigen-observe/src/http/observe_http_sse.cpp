// nexigen::observe — private SSE formatting, queue drain and heartbeat decisions.
#include "observe_http_sse.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "nexigen/observe/live_model.hpp"
#include "nexigen/observe/observe_envelope.hpp"

namespace nexigen::observe::detail {

std::string format_sse(std::uint64_t cursor, SseEventType type, const nlohmann::json& payload) {
    std::string out = "id: " + std::to_string(cursor) + "\nevent: " + std::string(to_string(type)) +
                      "\ndata: " + payload.dump() + "\n\n";
    return out;
}

nlohmann::json event_payload(const LiveModel& model, nlohmann::json payload) {
    return make_envelope_json(observe_mono_now_ns(), model.time_base(), std::move(payload));
}

bool queue_text(SseClientQueue& queue, bool& close_after_write, std::uint32_t kind,
                std::string text) {
    std::size_t offset = 0U;
    while (offset < text.size()) {
        const std::size_t take = std::min(text.size() - offset, kSseQueuePayloadBytes);
        const auto bytes = std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(text.data() + offset), take);
        if (!queue.push(kind, bytes)) {
            close_after_write = false;
            return false;
        }
        offset += take;
    }
    return true;
}

void append_chunk(std::string& out, SseClientQueue& queue, std::string_view text) {
    if (out.size() + text.size() + 64U > kMaxOutputBuffer) {
        queue.push(0U, std::span<const std::byte>{});
        return;
    }
    char header[32];
    const int written = std::snprintf(header, sizeof(header), "%zx\r\n", text.size());
    if (written <= 0) {
        return;
    }
    out.append(header, static_cast<std::size_t>(written));
    out.append(text);
    out.append("\r\n");
}

void drain_sse_queue(SseClientQueue& queue, std::string& out, std::uint64_t& sse_cursor,
                     std::uint64_t& client_sse_cursor, const LiveModel& model) {
    if (queue.consume_resync()) {
        const std::string resync =
            format_sse(++sse_cursor, SseEventType::ResyncRequired,
                       event_payload(model, nlohmann::json{{"last_cursor", client_sse_cursor},
                                                           {"reason", "slow_client"}}));
        append_chunk(out, queue, resync);
    }
    SseQueueBatch batch{};
    while (queue.peek(batch)) {
        if (out.size() + batch.len + 64U > kMaxOutputBuffer) {
            break;
        }
        append_chunk(out, queue,
                     std::string_view(reinterpret_cast<const char*>(batch.payload), batch.len));
        queue.advance();
    }
}

void send_sse_event(SseClientQueue& queue, bool& close_after_write, std::uint64_t& sse_cursor,
                    std::uint64_t& client_sse_cursor, std::uint64_t& delivered_cursor,
                    SseEventType type, nlohmann::json payload, const LiveModel& model) {
    const std::uint64_t cursor = ++sse_cursor;
    client_sse_cursor = cursor;
    const std::string text = format_sse(cursor, type, event_payload(model, std::move(payload)));
    if (!queue_text(queue, close_after_write, static_cast<std::uint32_t>(type), text)) {
        delivered_cursor = cursor;
    }
}

bool heartbeat_due(std::uint64_t now_ms, std::uint64_t last_write_ms,
                   std::uint64_t heartbeat_interval_ms, std::size_t output_size) noexcept {
    return now_ms >= last_write_ms && now_ms - last_write_ms >= heartbeat_interval_ms &&
           output_size < 60000U;
}

void append_heartbeat(std::string& out, SseClientQueue& queue) {
    append_chunk(out, queue, ": heartbeat\n\n");
}

DispatchResult make_sse_initial(const HeaderList& headers, std::uint64_t sse_cursor,
                                std::uint64_t& cursor_out, std::uint64_t& observe_seq_out) {
    DispatchResult result{};
    result.sse = true;
    std::string last_id = header_value(headers, "Last-Event-ID");
    std::uint64_t provided = 0U;
    if (!last_id.empty() && parse_u64(trim(last_id), provided)) {
        cursor_out = provided <= sse_cursor ? provided : sse_cursor;
    }
    observe_seq_out = 0U;
    return result;
}

} // namespace nexigen::observe::detail
