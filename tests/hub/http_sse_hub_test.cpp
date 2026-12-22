// Split from hub_test.cpp: socket-free SSE hub session/protocol seam tests.

#include "hub_test_support.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <nexigen/chrono/timestamp.hpp>

#include "http_sse_hub.hpp"

namespace {

using hub::detail::SseDecision;
using hub::detail::SseHub;
using hub::detail::SseOpenStatus;
using hub::detail::SseRequest;

[[nodiscard]] inline std::uint64_t monotonic_now_ns() noexcept {
    const auto now = nexigen::chrono::Timestamp::now();
    return now ? now->nanoseconds() : 0U;
}

void test_sse_hub_open_and_cursors() {
    Fixture fixture("sse_hub_open");
    hub::Discovery discovery;
    std::vector<std::string> roots{fixture.root};
    NX_CHECK(discovery.initialize(roots).has_value());
    hub::StreamManager streaming;
    NX_CHECK(streaming.sync(discovery.tree()).has_value());
    streaming.poll();
    const std::string id = stream_id(fixture, "app");

    {
        SseHub hub(discovery, streaming);
        SseRequest request;
        request.stream = "unknown";
        std::string output;
        const auto result = hub.open(request, output);
        NX_CHECK(result.status == SseOpenStatus::UnknownStream);
        NX_CHECK(result.session == 0);
        NX_CHECK(output.empty());
        NX_CHECK(hub.session_count() == 0);
        NX_CHECK(streaming.subscriber_count() == 0);
    }

    auto snapshot_for = [&](std::string since, std::string last_event_id) {
        SseHub hub(discovery, streaming);
        SseRequest request;
        request.stream = id;
        request.since = std::move(since);
        request.last_event_id = std::move(last_event_id);
        std::string output;
        const auto result = hub.open(request, output);
        NX_CHECK(result.status == SseOpenStatus::Opened);
        NX_CHECK(result.session != 0);
        // @scenario hub/http-api#SSE headers are correct
        NX_CHECK(contains(output, "HTTP/1.1 200 OK\r\n"));
        NX_CHECK(contains(output, "Content-Type: text/event-stream"));
        NX_CHECK(contains(output, "Transfer-Encoding: chunked"));
        NX_CHECK(!contains(output, "Content-Length"));
        NX_CHECK(contains(output, "event: snapshot_begin"));
        NX_CHECK(contains(output, "event: snapshot_end"));
        NX_CHECK(output.find("event: snapshot_begin") < output.find("event: snapshot_end"));
        NX_CHECK(hub.session_count() == 1);
        NX_CHECK(streaming.subscriber_count() == 1);
        return output;
    };

    const std::string all = snapshot_for("0", "");
    NX_CHECK(contains(all, "\"sequence\":1"));
    NX_CHECK(contains(all, "\"sequence\":2"));

    const std::string query_since = snapshot_for("1", "ignored:0");
    NX_CHECK(!contains(query_since, "\"sequence\":1"));
    NX_CHECK(contains(query_since, "\"sequence\":2"));

    const std::string header_resume = snapshot_for("", id + ":1");
    NX_CHECK(!contains(header_resume, "\"sequence\":1"));
    NX_CHECK(contains(header_resume, "\"sequence\":2"));

    for (const std::string_view header :
         {std::string_view("nocolon"), std::string_view("prefix:"), std::string_view("id:bad")}) {
        const std::string fallback = snapshot_for("", std::string(header));
        NX_CHECK(contains(fallback, "\"sequence\":1"));
        NX_CHECK(contains(fallback, "\"sequence\":2"));
    }
    const std::string invalid_since = snapshot_for("not-a-number", "");
    NX_CHECK(contains(invalid_since, "\"sequence\":1"));
    NX_CHECK(contains(invalid_since, "\"sequence\":2"));
    NX_CHECK(streaming.subscriber_count() == 0);
}

void test_sse_hub_tree_and_live() {
    Fixture fixture("sse_hub_live");
    hub::Discovery discovery;
    std::vector<std::string> roots{fixture.root};
    NX_CHECK(discovery.initialize(roots).has_value());
    hub::StreamManager streaming;
    NX_CHECK(streaming.sync(discovery.tree()).has_value());
    streaming.poll();
    const std::string id = stream_id(fixture, "app");

    SseHub hub(discovery, streaming);
    SseRequest tree_request;
    tree_request.tree_topic = "1";
    tree_request.stream = "unknown";
    std::string tree_output;
    const auto tree_open = hub.open(tree_request, tree_output);
    NX_CHECK(tree_open.status == SseOpenStatus::Opened);
    // @scenario hub/http-api#Tree snapshots are streamed
    NX_CHECK(contains(tree_output, "event: tree"));
    NX_CHECK(contains(tree_output, "\"suite_id\":\"hil\""));
    NX_CHECK(tree_output.find("event: tree") > tree_output.find("\r\n\r\n"));
    NX_CHECK(!contains(tree_output, "event: record"));

    const std::size_t unchanged_size = tree_output.size();
    NX_CHECK(hub.dispatch_live(tree_open.session, tree_output) == SseDecision::Keep);
    NX_CHECK(tree_output.size() == unchanged_size);

    make_dirs(fixture.artifacts + "/hil/alpha/1/attempt-0009");
    NX_CHECK(discovery.rescan().has_value());
    NX_CHECK(hub.dispatch_live(tree_open.session, tree_output) == SseDecision::Keep);
    NX_CHECK(tree_output.size() > unchanged_size);
    const std::size_t first_tree = tree_output.find("event: tree");
    NX_CHECK(tree_output.find("event: tree", first_tree + 1) != std::string::npos);

    std::string ignored;
    NX_CHECK(hub.dispatch_live(9999, ignored) == SseDecision::Keep);
    NX_CHECK(ignored.empty());
    hub.heartbeat(9999, std::numeric_limits<std::uint64_t>::max(), ignored);
    NX_CHECK(ignored.empty());
    hub.close(9999);

    const std::size_t early_size = tree_output.size();
    hub.heartbeat(tree_open.session, monotonic_now_ns(), tree_output);
    NX_CHECK(tree_output.size() == early_size);
    hub.heartbeat(tree_open.session, std::numeric_limits<std::uint64_t>::max(), tree_output);
    // @scenario hub/http-api#Heartbeat keeps the connection alive
    NX_CHECK(contains(tree_output, ": heartbeat"));
    const std::size_t heartbeat_size = tree_output.size();
    hub.heartbeat(tree_open.session, std::numeric_limits<std::uint64_t>::max(), tree_output);
    NX_CHECK(tree_output.size() == heartbeat_size);

    hub.close(tree_open.session);
    NX_CHECK(hub.session_count() == 0);
    hub.close(tree_open.session);

    SseRequest stream_request;
    stream_request.stream = id;
    stream_request.since = "0";
    std::string stream_output;
    const auto stream_open = hub.open(stream_request, stream_output);
    NX_CHECK(stream_open.status == SseOpenStatus::Opened);
    NX_CHECK(streaming.subscriber_count() == 1);
    // @scenario hub/http-api#Replay then live
    NX_CHECK(contains(stream_output, "event: snapshot_begin"));
    NX_CHECK(contains(stream_output, "event: snapshot_end"));
    NX_CHECK(contains(stream_output, "\"sequence\":2"));

    const std::size_t before_live = stream_output.size();
    NX_CHECK(hub.dispatch_live(stream_open.session, stream_output) == SseDecision::Keep);
    NX_CHECK(stream_output.size() == before_live);

    write_text(fixture.attempt_dir + "/app.jsonl", "{\"a\":1}\n{\"a\":2}\n{\"a\":3}\n");
    streaming.poll();
    NX_CHECK(hub.dispatch_live(stream_open.session, stream_output) == SseDecision::Keep);
    NX_CHECK(stream_output.size() > before_live);
    NX_CHECK(contains(std::string_view(stream_output).substr(before_live), "\"sequence\":3"));

    hub.close(stream_open.session);
    NX_CHECK(hub.session_count() == 0);
    NX_CHECK(streaming.subscriber_count() == 0);
}

void test_sse_hub_gaps() {
    Fixture fixture("sse_hub_gaps");
    hub::Discovery discovery;
    std::vector<std::string> roots{fixture.root};
    NX_CHECK(discovery.initialize(roots).has_value());
    hub::StreamLimits limits{};
    limits.ring_records = 1;
    limits.max_line_bytes = 64;
    limits.subscriber_bytes = 4096;
    hub::StreamManager streaming(limits);
    NX_CHECK(streaming.sync(discovery.tree()).has_value());
    streaming.poll();

    SseHub hub(discovery, streaming);
    SseRequest request;
    request.stream = stream_id(fixture, "app");
    request.since = "0";
    std::string output;
    const auto opened = hub.open(request, output);
    NX_CHECK(opened.status == SseOpenStatus::Opened);
    NX_CHECK(contains(output, "event: snapshot_begin"));
    NX_CHECK(contains(output, "event: gap"));
    NX_CHECK(contains(output, "event: record"));
    NX_CHECK(contains(output, "event: snapshot_end"));
    const std::size_t begin = output.find("event: snapshot_begin");
    const std::size_t record = output.find("event: record");
    const std::size_t gap = output.find("event: gap");
    const std::size_t end = output.find("event: snapshot_end");
    NX_CHECK(begin < record);
    NX_CHECK(record < gap);
    NX_CHECK(gap < end);

    write_text(fixture.attempt_dir + "/app.jsonl", std::string(200, 'x') + "\n");
    streaming.poll();
    const std::size_t before_live = output.size();
    NX_CHECK(hub.dispatch_live(opened.session, output) == SseDecision::Keep);
    NX_CHECK(output.size() > before_live);
    NX_CHECK(contains(std::string_view(output).substr(before_live), "event: gap"));

    hub.close(opened.session);
    NX_CHECK(hub.session_count() == 0);
    NX_CHECK(streaming.subscriber_count() == 0);
}

void test_sse_hub_overflow_and_backpressure() {
    Fixture fixture("sse_hub_overflow");
    hub::Discovery discovery;
    std::vector<std::string> roots{fixture.root};
    NX_CHECK(discovery.initialize(roots).has_value());
    hub::StreamLimits limits{};
    limits.subscriber_bytes = 1024;
    hub::StreamManager streaming(limits);
    NX_CHECK(streaming.sync(discovery.tree()).has_value());
    streaming.poll();

    {
        SseHub hub(discovery, streaming);
        SseRequest request;
        request.stream = stream_id(fixture, "metrics");
        request.since = "0";
        std::string output;
        const auto opened = hub.open(request, output);
        NX_CHECK(opened.status == SseOpenStatus::Opened);
        NX_CHECK(contains(output, "event: snapshot_end"));
        NX_CHECK(streaming.subscriber_count() == 1);
        SseRequest other_request;
        other_request.tree_topic = "1";
        std::string other_output;
        const auto other_opened = hub.open(other_request, other_output);
        NX_CHECK(other_opened.status == SseOpenStatus::Opened);
        NX_CHECK(hub.session_count() == 2);

        std::string many;
        for (int index = 0; index < 40; ++index) {
            many += "{\"slow\":" + std::to_string(index) + "}\n";
        }
        write_text(fixture.attempt_dir + "/metrics.jsonl", many);
        streaming.poll();
        // @scenario hub/http-api#Slow client is closed
        NX_CHECK(hub.dispatch_live(opened.session, output) == SseDecision::Close);
        hub.close(opened.session);
        NX_CHECK(hub.session_count() == 1);
        NX_CHECK(hub.dispatch_live(other_opened.session, other_output) == SseDecision::Keep);
        hub.close(other_opened.session);
        NX_CHECK(hub.session_count() == 0);
        NX_CHECK(streaming.subscriber_count() == 0);
    }

    {
        SseHub hub(discovery, streaming);
        SseRequest request;
        request.tree_topic = "1";
        std::string output;
        const auto opened = hub.open(request, output);
        NX_CHECK(opened.status == SseOpenStatus::Opened);
        output.assign(hub::detail::http_limits::max_client_output_bytes + 1, 'x');
        NX_CHECK(hub.dispatch_live(opened.session, output) == SseDecision::Close);
        output.resize(hub::detail::http_limits::max_client_output_bytes);
        NX_CHECK(hub.dispatch_live(opened.session, output) == SseDecision::Keep);
        NX_CHECK(hub.session_count() == 1);
        hub.close(opened.session);
        NX_CHECK(hub.session_count() == 0);
    }
}

void test_http_sse_hub() {
    test_sse_hub_open_and_cursors();
    test_sse_hub_tree_and_live();
    test_sse_hub_gaps();
    test_sse_hub_overflow_and_backpressure();
}

} // namespace

void run_hub_http_sse_hub_suites() {
    run_suite("http_sse_hub", test_http_sse_hub);
}
