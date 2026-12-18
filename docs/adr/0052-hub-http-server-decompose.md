# ADR 0052 — Hub HTTP server decomposition into router, SSE hub and transport seams

- **Status:** Accepted
- **Date:** 2026-12-18
- **Scope:** `src/hub/http_router.{hpp,cpp}`,
  `src/hub/http_sse_hub.{hpp,cpp}`, `src/hub/http_server.cpp`,
  `src/hub/http_transport.{hpp,cpp}`, `tests/hub/{http_routes_test.cpp,
  http_sse_hub_test.cpp,main.cpp}`, `tests/CMakeLists.txt`,
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`,
  `quality/{build-budget.tsv,traceability.tsv}`, `docs/architecture.md`,
  `docs/agents/architecture-rules.md`, `TODO.md`, `CHANGELOG.md`,
  `openspec/specs/hub/http-api/spec.md`
- **Change:** `openspec/changes/hub-http-server-decompose`
- **Specs:** `hub/http-api`
- **Gates:** `nexigen_hub_tests`, `nexigen_hub_cli_tests`,
  `nexigen_configure_equivalence`, `nexigen_complexity_gate`,
  `nexigen_build_budget_gate`, `nexigen_public_surface_gate`,
  `nexigen_header_closure_gate`, `nexigen_layering_gate`,
  `nexigen_link_graph_gate`, `nexigen_rtti_gate`,
  `quality.coverage.module hub` (both coverage tiers), and the eight-cell
  test matrix
- **Follows:** ADR 0015, ADR 0022, ADR 0046, ADR 0049, ADR 0051

## Context

`src/hub/http_server.cpp` was the largest remaining backend monolith after
the compile-surface and exec decomposition waves: **854 lines** with
`HttpServer::Impl` spanning lines 68–822 (~756 lines). It mixed four
responsibilities in one class:

- transport/control loop: listener bind/capture, epoll/eventfd/inotify setup,
  client accept/read/write/flush/close/interest, request buffering, timers,
  rescan and `run`;
- request parsing/limits and HTTP/1.1 response construction;
- route classification and JSON/asset handlers (`/api/health`, `/api/tree`,
  `/api/streams`, `/api/streams/<id>/recent`, `/api/events`, embedded assets,
  `400`/`404`/`405`, keep-alive);
- SSE session state/protocol handling (start, replay, snapshot/gap framing,
  tree topic, live dispatch, heartbeat, subscriber lifecycle, slow-client
  overflow close).

Earlier partial extractions (`src/hub/http_transport.{hpp,cpp}` 59 lines for
listen parsing, `src/hub/http_sse.{hpp,cpp}` 40 lines for SSE formatting) did
not split these seams. Unit tests only exercised the server over raw sockets
(`tests/hub/http_server_test.cpp` ~1000 lines), and `TODO.md` P3-30 recorded
the remaining split as open.

Baseline facts at `ddb4c1f`: 19 modules, 617 headers (`567` public + `50`
detail), 247 `src/` `.cpp`, hub headers 14, `header_ratio` ceiling 1.485
(567 / 382), `source_cpp` 247, hub coverage floor 97.0, no routing/SSE seam
unit tests.

## Decision

### D1. Socket-free routing seam `src/hub/http_router.{hpp,cpp}`

`http_router.hpp` declares the shared internal limits in
`detail::http_limits` (unchanged byte values: 4 KiB request line, 8 KiB
headers, request-size sum, 1 MiB client output, 64 clients, 15 s heartbeat,
1 s refresh), the framing result (`inspect_request_frame` with `Incomplete` /
`Ready` / `RequestLineTooLarge` / `HeadersTooLarge`), `HttpResponse` plus
`append_response`/`json_error_response`, the `SseRequest` descriptor
(`tree_topic`, `stream`, `since`, `last_event_id`), and `RouteResult`
(`Response` or `Sse`).

`route_request(const Discovery&, const StreamManager&, std::string_view)` owns
request-line parsing and classification via `core::http_parse`, URL
decoding/query/limit rules, read-only non-SSE handlers (`/api/health`,
`/api/tree`, `/api/streams`, `/api/streams/<id>/recent`, embedded assets),
error responses (`400 bad request/bad version`, `405 read only`, `404 not
found/unknown stream`), connection keep-alive parsing, JSON/asset response
bodies and HTTP/1.1 header formatting. It never touches sockets, epoll, client
buffers or output state; `/api/events` returns the SSE descriptor without
opening a session.

### D2. Socket-free SSE seam `src/hub/http_sse_hub.{hpp,cpp}`

`detail::SseHub` owns all SSE session state (`tree_topic`, `subscriber`,
`last_tree_revision`, `last_heartbeat_ns`) keyed by opaque session ids and
holds references to `Discovery`/`StreamManager`. It performs:

- `open`: unknown-stream rejection (`UnknownStream`, no output/session),
  headers plus initial tree snapshot or stream `subscribe` snapshot
  (cursor from query `since`, falling back to `Last-Event-ID` suffix after
  the last colon, invalid cursors falling back to 0), snapshot begin/end and
  replay gap/record order;
- `dispatch_live`: tree revision events, live `take` gap/record ordering,
  subscriber overflow close decision and 1 MiB output backpressure decision;
- `heartbeat`: interval check and `: heartbeat` chunk append;
- `close`/destructor: unsubscribe and erase session state.

Every frame is appended through the existing `http_sse` helpers and
`append_chunked` (`<hex>\r\n<data>\r\n`) to a caller-supplied in-memory output
string. The hub contains no socket, epoll, `send`, fd or `HttpServer::Client`
definitions; transport performs the actual socket close and chunked
`0\r\n\r\n` terminator when the hub returns `Close`.

### D3. Transport seam `src/hub/http_server.cpp` and `http_transport` helpers

`HttpServer::Impl` retains only transport/control ownership: listener,
epoll, eventfd, inotify, `clients` map (`fd`, `input`, `output`,
`close_after_write`, `sse_session`), descriptor lifecycle, start/stop,
accept/close/read/write, request draining and framing limits, timer/rescan,
epoll event dispatch, live dispatch delegation, output draining and the
blocking `run` loop. Public `HttpServer` wrappers and `to_string` are
unchanged.

Low-level socket/epoll helpers are free functions in the existing
`src/hub/http_transport.{hpp,cpp}` (`bind_listen_socket`,
`capture_bound_port`, `create_epoll_set`, `register_poll_sources`,
`accept_clients`, `update_interest`, `flush_client_output`,
`wait_epoll_events`) so the transport contract stays in the transport helper
unit while `Impl` keeps all ownership, ordering and failure cleanup
semantics. `src/hub/http_transport.cpp` grows 59 → 213 lines; no new
translation unit beyond the two planned seams is added. `src/hub/CMakeLists.txt`
needs no edit because its existing `src/hub/*.cpp` glob owns both new units.
No `include/` header, module rank/edge, public surface or target link graph
changes; the new `.hpp` files are source-private under `src/hub/`.

### D4. Tests, budgets, docs and facts

`tests/hub/http_routes_test.cpp` and `tests/hub/http_sse_hub_test.cpp` join the
existing `nexigen_hub_tests` target (no new CTest name) and exercise the two
seams directly using `NX_CHECK`, fixture `Discovery`/`StreamManager` and
in-memory output strings with no sockets. `nexigen_hub_tests` receives the
private include path `${PROJECT_SOURCE_DIR}/src/hub`; `tests/hub/main.cpp`
calls `run_hub_http_internals_suites()`. Existing raw-socket/fuzz/fault/
pressure `http_server_test.cpp` cases remain the end-to-end oracle unchanged.

`quality/build-budget.tsv` lowers `header_ratio` 1.485 → 1.477
(567 public headers / 384 `.cpp` = 1.4766, shrink-only, ADR cell stays `-`),
`source_cpp` facts move 247 → 249, and both configure fixtures add
`http_router.cpp` and `http_sse_hub.cpp` to the `nexigen_hub SOURCES` row.
The canonical COM reconfigure also refreshed the already-current
`nexigen_mcap_bench_impl` exception/link rows in the COM fixture to match the
checked-in `mcap_bench_exceptions` CMake wiring; no CMake rule changed in this
change.
`docs/architecture.md` names the three internal seams; the architecture-rules
refinement log records the rule 7.2 large-TU split; `TODO.md` P3-30 is closed
with outcome; `quality/traceability.tsv` notes the direct seam tests;
`CHANGELOG.md` records the change; the `hub/http-api` spec delta adds the
seam requirement and scenarios on archive.

## Measurements

| Metric | Before | After |
|---|---:|---:|
| `src/hub/http_server.cpp` lines | 854 | 398 |
| `HttpServer::Impl` lines | ~756 | 339 |
| `src/hub/http_router.cpp` lines | — | 236 (header 95) |
| `src/hub/http_sse_hub.cpp` lines | — | 173 (header 87) |
| `src/hub/http_transport.cpp` lines | 59 | 213 (header 81) |
| Functions over CCN 12 in touched hub files | — | 0 (target 12; hard 15) |
| `source_cpp` | 247 | 249 |
| `header_ratio` ceiling / measured | 1.485 / 1.484 | 1.477 / 1.477 (567/384) |
| Hub headers / total headers | 14 / 617 | 14 / 617 (567 public + 50 detail) |
| Public surface | 567 | 567 |
| Modules / edges / targets | 19 / 68 / 32 | 19 / 68 / 32 |
| Hub coverage floor / measured (COM-free and COM) | 97.0 | 97.0 / 97.5 (1546/1586 lines, 90.5% branches) |

Every touched/new function in
`http_server.cpp`, `http_router.cpp`, `http_sse_hub.cpp` and
`http_transport.cpp` passes the CCN ≤ 12 target check
(`check_complexity.py --threshold 12`); all repo-wide functions stay within
the existing hard CCN 15 gate.

## Behavior preservation and verification

- Routing and SSE logic was moved verbatim: parse/status/reason/body/header
  bytes, query and URL-decode fallback rules, `Last-Event-ID` casing,
  whitespace and colon-suffix cursor rules, snapshot boundary/gap ordering,
  tree revision events, heartbeat 15 s timestamp, subscriber overflow and
  1 MiB output backpressure close decisions, and chunked close terminator
  timing are unchanged.
- Existing `http_server_test.cpp` cases/assertions are untouched and pass;
  new direct suites add 114 routing checks and 148 SSE hub checks
  (`http_routes`, `http_sse_hub`).
- Static gates: `check_complexity.py --threshold 12` on touched files,
  `check_build_budget.py --root .`, `check_public_surface.py` (567),
  `check_header_closure.py` (24 within budget), `check_layering.py` (0
  baseline), `check_link_graph.py` (32/19, 0 baseline), `check_json_free.py`,
  `check_header_prints.py`, `check_rtti_policy.py`, `run-quality-gates.sh`,
  both configure-equivalence modes, and the eight-cell matrix all pass on the
  final tree.
- Coverage: both tiers pass with `hub` at **97.5%** (1546/1586 lines, 90.5%
  branch; COM-free total 95.7%, COM total 95.1%), above the unchanged 97.0
  floor. Exact per-cell matrix timings, pass/skip totals and coverage evidence
  are recorded in `design.md` "Recorded evidence" and `CHANGELOG.md`.

## Rejected alternatives

- **Class-only split inside `http_server.cpp`:** reduces class size on paper
  but keeps routing/SSE coupled to sockets and `Client` state, leaving no
  socket-free unit-test seam and no coverage improvement for edge decisions.
- **New public or glue `include/nexigen/hub/` headers:** would change the
  installed/public header surface and header budget; internal seams belong
  under `src/hub/` and stay out of the installed surface.
- **A new test executable/CTest name:** adds test identifiers and
  traceability churn without benefit; extending `nexigen_hub_tests` preserves
  the existing traceability contract and raw-socket oracle.
- **Putting socket/epoll helpers in `http_router.cpp` or a third new `.cpp`:**
  violates the socket-free routing seam or changes `source_cpp`/header-ratio
  and configure fixtures beyond the planned two units; reusing
  `http_transport` keeps the transport seam cohesive.
- **Relaxing the 97.0 coverage floor or header/build budgets:** not needed;
  direct seam tests cover the new branches and the header ratio ceiling only
  decreases.
