// nexigen::hub — socket-free SSE session/protocol hub
// (change hub-http-server-decompose; spec hub/http-api).
#include "http_sse_hub.hpp"

#include <cstdio>
#include <optional>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <nexigen/chrono/timestamp.hpp>
#include <nexigen/core/http_parse.hpp>
#include <nexigen/hub/discovery.hpp>
#include <nexigen/hub/gap_marker.hpp>
#include <nexigen/hub/hub_tree.hpp>
#include <nexigen/hub/stream_record.hpp>
#include <nexigen/hub/streaming.hpp>

#include "http_sse.hpp"

namespace nexigen::hub::detail {

namespace {

using detail::sse_gap;
using detail::sse_headers;
using detail::sse_record;
using detail::sse_tree_event;

[[nodiscard]] inline std::uint64_t monotonic_now_ns() noexcept {
    const auto now = nexigen::chrono::Timestamp::now();
    return now ? now->nanoseconds() : 0U;
}

void append_chunked(std::string& output, std::string_view data) noexcept {
    if (data.empty()) {
        return;
    }
    char size_line[32];
    const int size_len = std::snprintf(size_line, sizeof(size_line), "%zx\r\n", data.size());
    output.append(size_line, static_cast<std::size_t>(size_len));
    output.append(data.data(), data.size());
    output.append("\r\n", 2);
}

[[nodiscard]] std::uint64_t parse_since(std::string_view since_query,
                                        std::string_view last_event_id) {
    std::string since_text(since_query);
    if (since_text.empty() && !last_event_id.empty()) {
        const std::size_t colon = last_event_id.rfind(':');
        if (colon != std::string_view::npos) {
            since_text = std::string(last_event_id.substr(colon + 1));
        }
    }
    std::uint64_t since = 0;
    if (!since_text.empty()) {
        for (const char c : since_text) {
            if (c < '0' || c > '9') {
                since = 0;
                break;
            }
            since = since * std::uint64_t{10} + static_cast<std::uint64_t>(c - '0');
        }
    }
    return since;
}

} // namespace

SseHub::SseHub(Discovery& discovery, StreamManager& streaming) noexcept
    : discovery_(discovery), streaming_(streaming) {}

SseHub::~SseHub() {
    for (auto& [id, session] : sessions_) {
        static_cast<void>(id);
        if (session.subscriber != 0) {
            streaming_.unsubscribe(session.subscriber);
        }
    }
}

SseOpenResult SseHub::open(const SseRequest& request, std::string& output) noexcept {
    const bool tree_topic = request.tree_topic == "1";
    if (!tree_topic && !request.stream.empty() &&
        find_stream(discovery_.tree(), request.stream) == nullptr) {
        return SseOpenResult{SseOpenStatus::UnknownStream, 0};
    }

    Session session{};
    session.last_heartbeat_ns = monotonic_now_ns();
    output += sse_headers();

    if (tree_topic) {
        session.tree_topic = true;
        session.last_tree_revision = discovery_.revision();
        nlohmann::json document;
        to_json(document, discovery_.tree());
        append_chunked(output, sse_tree_event(document));
    } else {
        const std::uint64_t since = parse_since(request.since, request.last_event_id);
        std::vector<StreamRecord> snapshot;
        std::optional<GapMarker> gap;
        session.subscriber = streaming_.subscribe(request.stream, since, snapshot, gap);
        append_chunked(output, "event: snapshot_begin\ndata: {}\n\n");
        for (const StreamRecord& record : snapshot) {
            append_chunked(output, sse_record(record));
        }
        if (gap.has_value()) {
            append_chunked(output, sse_gap(*gap));
        }
        append_chunked(output, "event: snapshot_end\ndata: {}\n\n");
    }

    const std::uint64_t session_id = next_session_++;
    sessions_.emplace(session_id, session);
    return SseOpenResult{SseOpenStatus::Opened, session_id};
}

SseDecision SseHub::dispatch_live(std::uint64_t session_id, std::string& output) noexcept {
    const auto found = sessions_.find(session_id);
    if (found == sessions_.end()) {
        return SseDecision::Keep;
    }
    Session& session = found->second;
    if (session.tree_topic) {
        if (session.last_tree_revision != discovery_.revision()) {
            session.last_tree_revision = discovery_.revision();
            nlohmann::json document;
            to_json(document, discovery_.tree());
            append_chunked(output, sse_tree_event(document));
        }
    } else if (session.subscriber != 0) {
        std::vector<StreamRecord> records;
        std::vector<GapMarker> gaps;
        streaming_.take(session.subscriber, records, gaps);
        for (const GapMarker& gap : gaps) {
            append_chunked(output, sse_gap(gap));
        }
        for (const StreamRecord& record : records) {
            append_chunked(output, sse_record(record));
        }
        if (streaming_.overflowed(session.subscriber)) {
            return SseDecision::Close;
        }
    }
    if (output.size() > http_limits::max_client_output_bytes) {
        return SseDecision::Close;
    }
    return SseDecision::Keep;
}

void SseHub::heartbeat(std::uint64_t session_id, std::uint64_t now_ns,
                       std::string& output) noexcept {
    const auto found = sessions_.find(session_id);
    if (found == sessions_.end()) {
        return;
    }
    Session& session = found->second;
    if (now_ns - session.last_heartbeat_ns >= http_limits::heartbeat_interval_ns) {
        session.last_heartbeat_ns = now_ns;
        append_chunked(output, ": heartbeat\n\n");
    }
}

void SseHub::close(std::uint64_t session_id) noexcept {
    const auto found = sessions_.find(session_id);
    if (found == sessions_.end()) {
        return;
    }
    if (found->second.subscriber != 0) {
        streaming_.unsubscribe(found->second.subscriber);
    }
    sessions_.erase(found);
}

} // namespace nexigen::hub::detail
