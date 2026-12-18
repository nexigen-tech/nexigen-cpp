# Proposal

## Why

`src/hub/http_server.cpp` is the largest backend monolith left after the compile-surface waves:
**854 lines** with `HttpServer::Impl` at ~756 lines (`src/hub` total 3 009 lines including
helpers). It still mixes four responsibilities in one class:

- transport/control loop:
  `bind_listen`, `create_epoll_set`, `register_poll_sources`, `accept_clients`,
  `read_client`/`write_client`/`flush_client`/`close_client`, `dispatch_event`, `timers`,
  `run`;
- request parsing/limits and HTTP/1.1 response construction (`respond`, `respond_json`,
  request line/header bounds, keep-alive framing);
- route classification and JSON/asset handlers for `/api/health`, `/api/tree`,
  `/api/streams`, `/api/streams/<id>/recent`, `/api/events`, and embedded web assets;
- SSE session state/protocol handling (`start_sse`, `append_sse`, `dispatch_live`,
  heartbeat, tree events, subscriber lifecycle, slow-client overflow closing).

Earlier partial extractions (`src/hub/http_transport.{hpp,cpp}` 59 lines for listen parsing,
`src/hub/http_sse.{hpp,cpp}` 40 lines for SSE formatting) did not split these responsibilities:
routing and SSE state remain inline in `HttpServer::Impl`, most unit tests only exercise the
server through raw sockets (`tests/hub/http_server_test.cpp` ~998 lines), and `TODO.md`
P3-30 explicitly records the remaining `HttpServer::Impl` split as open.

The decomposition is the next architecture priority after `definitions-support-registry`: it
lowers the largest non-UI implementation file, gives pure routing and SSE protocol seams
direct unit tests, preserves the already-contracted HTTP/SSE behavior and limits, and can be
done without changing public headers, module rank/link edges or target ownership (CMake's
existing `src/hub/*.cpp` glob picks up internal units; only configure fixtures and the
`source_cpp`/`header_ratio` facts/budget numbers adjust).

## What Changes

- **Extract internal routing seam `src/hub/http_router.{hpp,cpp}`.** Move request-line/target
  parsing, route classification, non-SSE handlers and bounded HTTP response construction out
  of `HttpServer::Impl`: `/api/health`, `/api/tree`, `/api/streams`,
  `/api/streams/<id>/recent` (with limit/query/URL-decode semantics), embedded asset routes
  (`/`, `/index.html`, `/app.js`, `/style.css`), `400`/`404`/`405` and keep-alive headers;
  return a route outcome/response structure and an SSE request descriptor for `/api/events`
  (tree/stream/since/Last-Event-ID) without touching sockets, epoll, or client output buffers.
  Shared HTTP limits (`4 KiB` request line, `8 KiB` headers, max request bytes, output/client
  limits) live in an internal header and remain byte-identical.
- **Extract internal SSE protocol/session seam `src/hub/http_sse_hub.{hpp,cpp}`.** Move SSE
  client/session state and protocol behavior out of `HttpServer::Impl`: start/reject unknown
  stream, replay snapshot boundaries/gaps, last-event-id cursor handling, tree-topic revision
  events, live `StreamManager::take` dispatch, heartbeat timestamps, subscriber
  register/unregister, overflow/slow-client close decisions and chunked SSE frame appending
  through existing `http_sse` helpers. The hub operates on an output buffer/callback and
  `Discovery`/`StreamManager` references, never on sockets or epoll; the server calls it when
  accepting requests/events or on timer/live dispatch and performs any actual socket close.
- **Slim `src/hub/http_server.cpp` to the transport/control seam.** Keep `HttpServer::Impl`
  owning listener/epoll/eventfd/inotify, `clients` map with fd/input/output/close flags,
  request buffering limits/draining, timer/rescan scheduling, event dispatch and `run`,
  plus the existing public `HttpServer` wrappers and `to_string`. Extract the low-level
  socket/epoll helper functions (`bind_listen_socket`, `capture_bound_port`,
  `create_epoll_set`, `register_poll_sources`, `accept_clients` template,
  `update_interest`, `flush_client_output`, `wait_epoll_events`) into existing
  `src/hub/http_transport.{hpp,cpp}` while `Impl` keeps ownership/control and calls them.
  Delegate request handling to `http_router` and SSE operations to `http_sse_hub`; reuse
  existing `http_transport` listen parsing and `http_sse` helpers; target `http_server.cpp`
  **≤ 400 lines** (from 854), `http_router.cpp` ≤ 350, `http_sse_hub.cpp` ≤ 300, every
  function CCN ≤ 12 (hard limit 15, existing gate).
- **Add direct internal unit tests.** Add `tests/hub/http_routes_test.cpp` and
  `tests/hub/http_sse_hub_test.cpp` to the existing `nexigen_hub_tests` target (same CTest
  name, no new public headers; add `src/hub` as a private include dir for tests and invoke a
  new `run_hub_http_internals_suites()` from `tests/hub/main.cpp`). Cover route
  classification/response status/body/headers/limits/keep-alive/asset paths/recent/query
  errors and SSE replay/snapshot gaps/tree events/live dispatch/heartbeat/overflow/close
  decisions using fixture `Discovery`/`StreamManager` and in-memory output buffers, with no
  sockets; keep the existing raw-socket/fuzz/fault/pressure `http_server_test.cpp` cases
  passing unchanged.
- **Update metadata, budgets, docs and ADR.** Add ADR 0052
  (`docs/adr/0052-hub-http-server-decompose.md`) with before/after file/Impl line counts,
  seam responsibilities, CCN/coverage evidence and behavior preservation. Because two new
  `src/hub/*.cpp` files enter the existing hub glob:
  - `source_cpp` facts update `247 -> 249` (via `--write` after archive/implementation);
    hub headers stay 14, total headers 617 = 567 public + 50 detail, public surface 567,
    modules/ranks/edges/targets unchanged;
  - `quality/build-budget.tsv` `header_ratio` is lowered to the measured ceiling (currently
    1.485 at 567/382; after two unit files 567/384 ≈ 1.4766, set ceiling `1.477`, shrink-only
    in the same change, no ADR relaxation);
  - `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` update the `nexigen_hub`
    `SOURCES` row for `http_router.cpp`/`http_sse_hub.cpp` and `nexigen_configure_equivalence`
    is re-verified in both modes;
  - `docs/architecture.md` hub section names the three internal seams; `TODO.md` P3-30 moves
    to `[x]` with outcome (and the stale `decompose-exec` follow-up mention of open P3-30 is
    updated truthfully); `quality/traceability.tsv` `hub/http-api` note is updated; sync the
    `hub/http-api` spec delta (`HTTP server separates routing, SSE hub and transport seams`),
    add `CHANGELOG.md` entry.
- **Verify behavior and coverage.** Run `nexigen_hub_tests` and
  `nexigen_hub_cli_tests` when tools exist, both coverage tiers (`scripts/validate.sh --tier
  coverage`, `--tier coverage-com --j 64`), packaging smoke as needed, the full ordered
  eight-cell matrix `scripts/run-test-matrix.sh -j 64`, and all static/OpenSpec gates. Keep
  hub line coverage at or above the `coverage.module hub 97.0` ratchet floor; add tests if
  needed rather than lowering a floor.

## Capabilities

### Modified Capabilities

- `hub/http-api`: `HttpServer` internals are separated into socket-free routing/response
  building, socket-free SSE session/protocol handling, and the epoll/socket transport loop;
  public API, limits, status codes, headers, JSON, embedded assets and SSE behavior remain
  unchanged, with direct unit tests for routing and SSE seams plus the existing raw-socket
  integration suite.

## Impact

- **Files:** new `src/hub/http_router.{hpp,cpp}`, `src/hub/http_sse_hub.{hpp,cpp}` (internal,
  not installed/public headers), rewritten `src/hub/http_server.cpp`, expanded
  `src/hub/http_transport.{hpp,cpp}` (low-level socket/epoll helpers), new
  `tests/hub/http_routes_test.cpp`, `tests/hub/http_sse_hub_test.cpp`, updated
  `tests/hub/main.cpp`, `tests/CMakeLists.txt` (hub test sources/private `src/hub` include),
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`, `quality/build-budget.tsv`,
  `quality/traceability.tsv`, `docs/adr/0052-hub-http-server-decompose.md`,
  `docs/architecture.md`, `docs/agents/architecture-rules.md` (refinement log if updated),
  `openspec/specs/hub/http-api/spec.md` (via archive), `TODO.md`, `CHANGELOG.md`, generated
  facts regions; no `include/` files or new compiled test targets.
- **Gates:** `nexigen_hub_tests` (existing plus new internal suites), `nexigen_hub_cli_tests`,
  `nexigen_configure_equivalence`, `check_build_budget` (lowered `header_ratio`, no ceiling
  increase), `check_header_closure`, `check_public_surface` (567), `check_layering`,
  `check_link_graph` (19/68/32), `check_rtti_policy`, `check_complexity` (CCN ≤ 15, target
  12), coverage tiers with `hub` ≥ 97.0, full eight-cell matrix, `scripts/run-quality-gates.sh`,
  `openspec validate hub-http-server-decompose --strict`.
- **Performance / latency / memory:** no runtime protocol, status, payload, allocation or
  latency changes; hub work stays cold path in its own epoll loop. Splitting translation units
  does not change headers or public API; it adds two small cold-path `.cpp` files, lowers
  `header_ratio`, and adds direct tests; no hot-path code touched.
- **Risk:** moving request parsing/routing and SSE state must preserve subtle edge cases:
  request-line/header limits, `400/404/405`, keep-alive framing, URL decode/query limits,
  `Last-Event-ID` case-insensitivity, snapshot boundary/gap ordering, tree revisions,
  heartbeat timing, slow-client close and epoll interest/output behavior. Mitigate by moving
  logic verbatim into seams, keeping existing raw-socket/fuzz/fault/pressure tests green,
  adding seam unit tests and running coverage/matrix/sanitizers. Internal headers in `src/hub/`
  do not enter the installed surface; verify `check_public_surface`, `check_link_graph`,
  `check_header_closure` and configure fixtures.
