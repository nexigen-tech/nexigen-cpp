# Design

## Context

See `proposal.md` — Why. Facts at the start of this change (2026-12-18, clean tree at
`ddb4c1f`):

- Current facts: 19 modules, 617 headers (`567` public + `50` detail), 247 `src/` `.cpp`,
  capabilities `196`, requirements `1505`, scenarios `4292`, ADRs `50`, archived_changes `318`.
- `src/hub/http_server.cpp`: **854 lines**, `struct HttpServer::Impl` lines 68–822 (~756
  lines) with `Client` state (`fd`, `input`, `output`, `close_after_write`, `sse`, `chunked`,
  `tree_topic`, `subscriber`, `last_tree_revision`, `last_heartbeat_ns`), listener/epoll/eventfd
  state, limits constants (`max_request_line_bytes=4 KiB`, `max_header_bytes=8 KiB`,
  `max_request_bytes`, `max_client_output_bytes=1 MiB`, `max_clients=64`,
  `heartbeat_interval_ns=15 s`, `refresh_interval_ns=1 s`), routing handlers
  (`handle_health/tree/streams/recent/events/assets/request`), SSE start/append/dispatch,
  transport/client I/O (`bind_listen`, `accept_clients`, `close_client`, `update_interest`,
  `flush_client`, `drain_input`, `process_requests`, `read_client`, `write_client`),
  timer/rescan (`try_rescan`, `timers`), epoll event dispatch and `run`; public wrappers lines
  824–852.
- Existing internal helpers: `src/hub/http_transport.{hpp,cpp}` (21+59 lines, listen address
  parsing), `src/hub/http_sse.{hpp,cpp}` (21+40 lines, SSE frame formatting helpers:
  `sse_headers`, `sse_record`, `sse_gap`, `sse_tree_event`, `json_text`); `src/hub/CMakeLists.txt`
  uses `file(GLOB NEXIGEN_HUB_SOURCES CONFIGURE_DEPENDS "src/hub/*.cpp")` so new `.cpp` files
  are auto-owned by `nexigen_hub` (no CMake source-list edit in `src/hub/CMakeLists.txt`, but
  configure fixtures capture the resolved SOURCES list).
- Other hub sources: `streaming.cpp` 710, `discovery.cpp` 593, `web_assets.cpp` 376,
  `hub_format.cpp` 335; hub public headers 14 (all under `include/nexigen/hub/`); hub target
  `nexigen_hub` links `nexigen_core nexigen_exec` PUBLIC, `Threads::Threads` PRIVATE.
  Tests: `tests/hub/http_server_test.cpp` ~998 lines with raw-socket route/SSE/keep-alive/
  heartbeat/fuzz/fault/pressure/backpressure suites; `nexigen_hub_tests` target in
  `tests/CMakeLists.txt` currently compiles `hub/{main,model_test,discovery_test,
  streaming_test,web_assets_test,http_server_test}.cpp`; `tests/hub/main.cpp` calls five
  `run_hub_*_suites()` functions; no seam-level unit tests for routing or SSE.
- `quality/ratchet.tsv`: `coverage.module hub 97.0 97.0 - 0015-module-layering.md`.
  `quality/build-budget.tsv`: `header_ratio 1.485` for 567 public headers / 382 `src`+`tools`
  `.cpp` (currently 247 src + 135 tools = 382; 567/382 = 1.4843). Adding two `src/hub/*.cpp`
  gives 249 src + 135 tools = 384; 567/384 = 1.4766.
- `openspec/specs/hub/http-api/spec.md` has 10 requirements/37 scenarios covering listener/
  routes/SSE/errors/assets/observation-only/cold-path/headers/refresh failures; no requirement
  about internal seams. `TODO.md` P3-30 records `hub/http_server.cpp` split as open with
  partial transport/SSE formatting extraction; `decompose-exec` follow-up sentence still names
  P3-30 as remaining open item.
- No runtime/concurrent hot-path change: all HTTP/SSE work already runs in the hub's epoll
  control loop; `HttpServer::Impl` owns no application hot-path state.

## Goals / Non-Goals

**Goals:**

- Separate `HttpServer` internals into three testable seams: socket-free routing/response
  construction in `src/hub/http_router.{hpp,cpp}`, socket-free SSE session/protocol handling in
  `src/hub/http_sse_hub.{hpp,cpp}`, and epoll/socket transport/client control in slimmed
  `src/hub/http_server.cpp`.
- Preserve all public API/header locations, HTTP status codes/bodies/headers/limits,
  keep-alive, asset serving, SSE replay/snapshot/gap/tree/live/heartbeat/overflow,
  `Last-Event-ID` casing/whitespace/cursor rules, diagnostics/fault-injection and cold-path
  behavior byte-for-byte; keep existing raw-socket tests passing unchanged.
- Add direct unit tests for routing and SSE seams without sockets, keep `nexigen_hub_tests` /
  `nexigen_hub_cli_tests` and hub line coverage ≥ 97.0.
- Reduce `http_server.cpp` from 854 to ≤ 400 lines (Impl ≤ 350), new compiled units ≤ 350/300
  lines, every function CCN ≤ 12 target / 15 hard; no new public headers or module/edge/target
  changes; update `source_cpp` 247→249, `header_ratio` ceiling 1.485→1.477 (shrink-only),
  configure fixtures, docs/ADR/TODO/CHANGELOG/spec and facts.

**Non-Goals:**

- No protocol/endpoint/JSON/SSE wire/asset/behavior change, no new HTTP methods or endpoints,
  no auth/control endpoints, no change to limits/timeouts/headers/assets content.
- Do not change public headers under `include/nexigen/hub/` (no new public/detail headers),
  target link graph, module rank, hub target sources ownership, or `src/hub/http_transport`/
  `http_sse` public behavior; internal `src/hub/*.hpp` headers stay source-private and are not
  installed or exposed to other modules.
- Do not touch P3-38(b), dashboard, GUI/exec/synchro tasks or other modules; do not relax
  coverage/header/build budgets or skip tests.
- Do not create a new CTest executable/name unless necessary; add new suites to existing
  `nexigen_hub_tests` so test identifiers/traceability stay `nexigen_hub_tests`.

## Decisions

### D1. Routing seam `src/hub/http_router.{hpp,cpp}`

- Move all request parsing/route decision/response construction logic out of
  `HttpServer::Impl`:
  - shared internal limits/settings constants (`http_limits`: `max_request_line_bytes`,
    `max_header_bytes`, `max_request_bytes`, `max_client_output_bytes`, `max_clients`,
    `heartbeat_interval_ns`, `refresh_interval_ns`) declared in `http_router.hpp` (internal
    header; no installed header);
  - `parse_request`/route classification using `core::http_parse` and `core::fault_injection`
    behavior unchanged (request line/header parsing, `RequestLineError` → `400 bad request/
    bad version`/`405 read only`, URL decode/limit parsing, query parameter names, `Last-Event-
    ID` extraction case-insensitively, asset path match, recent stream id validation);
  - non-SSE handlers/response construction: `/api/health`, `/api/tree` (`discovery.tree()`
    JSON), `/api/streams` (`all_streams(discovery.tree())`), `/api/streams/<id>/recent`
    (`find_stream`, `streaming.limits().ring_records`, `streaming.recent`), assets (`/`,
    `/index.html`, `/app.js`, `/style.css` via `web_assets.hpp`), errors (`400`/`404`/`405`,
    JSON error bodies) and response formatting (`HTTP/1.1`, `Content-Type`, `Content-Length`,
    `Cache-Control: no-store`, `Connection: keep-alive|close`, keep-alive flag); no socket or
    epoll calls and no `Client` state;
  - return a small internal `RouteResult`/`HttpResponse` plus an `SseRequest` descriptor
    (`tree_topic`, `stream`, `since`, `last_event_id`) for `/api/events`; helper
    `http_response` can be applied to server/client output by transport.
- `http_router` may take `const Discovery&`/`const StreamManager&` (and `nlohmann::json`
  builders) for read-only handlers; it never calls `streaming.recent`? (read-only recent call
  is okay; subscription happens in SSE hub) and never mutates server/discovery state. Keep
  exact wording/ordering/body formatting and CCN ≤ 12 per function; file target ≤ 350 lines.
- Unit tests `tests/hub/http_routes_test.cpp` exercise request parsing/classification and
  response bytes for all routes/errors/limits/keep-alive/assets/recent/query edge cases using
  a lightweight `Discovery`/`StreamManager` fixture where needed, asserting status/headers/body
  and no socket creation; do not duplicate raw socket loop tests.

### D2. SSE seam `src/hub/http_sse_hub.{hpp,cpp}`

- Define an internal `SseHub` (or equivalent internal class) that owns all SSE session/protocol
  state and behavior currently in `Impl::start_sse`, `append_sse`, `dispatch_live`, SSE
  heartbeat/timer and per-client SSE fields:
  - start request for `/api/events`: parse `tree=1` vs `stream=`/`since`/`Last-Event-ID`
    cursor rules exactly (`unknown stream` → 404 result returned to router/transport; tree
    topic initial tree event; stream subscription via `StreamManager::subscribe`, snapshot
    begin/end, replay records, gap markers; header chunking via existing `http_sse.hpp` helpers);
  - `append_chunked` (`<hex size>\r\n<data>\r\n`), tree revision event, live `streaming.take`
    dispatch with gaps/records, overflow -> disconnect decision, heartbeat append decision,
    client/session register/unregister/`close` unsubscribing, and output-size/backpressure
    limit decision;
  - operate on an output buffer/callback and `Discovery&`/`StreamManager&`; no sockets,
    `epoll`, `accept`, `send`, or `HttpServer::Client` definitions; return a `Close`/`Keep`
    decision for the transport when a session must be closed (slow/overflow) and expose
    stats/counters needed by server `to_string` if any.
- `HttpServer::Impl` still owns the physical `Client` record (fd, input/output buffers,
  close-after-write/chunked transport flags, epoll registration) and calls `SseHub` when a
  route returns an SSE request, on live dispatch/timers, and on client close; actual socket
  close/unsubscribe timing preserved (unsubscribe on close, `send("0\r\n\r\n")` for chunked on
  close before closing fd, `epoll_ctl(DEL)`, erase client).
- `tests/hub/http_sse_hub_test.cpp` directly drives start/replay/last-event-id/query/tree/
  live/heartbeat/overflow/close with fixture `Discovery`/`StreamManager` and in-memory output
  buffers (no sockets), verifying snapshot boundaries/gaps/event order/frames and close
  decisions; existing raw-socket SSE tests remain end-to-end contract.

### D3. Transport seam `src/hub/http_server.cpp` and `http_transport` helpers

- Keep transport/control and public wrappers in `http_server.cpp`: `HttpServer::Impl`
  with `Discovery&`/`StreamManager&` refs, listener/epoll/eventfd/inotify descriptors,
  `clients` map/byte buffers, `start`/`stop`, `accept_clients`, `close_client`,
  `drain_input`/`process_requests` (framing bounds using router limits),
  `read_client`/`write_client`, `dispatch_event`, `dispatch_live` (delegating to SSE hub),
  `try_rescan`/`timers`/`drain_client_outputs`/`run`; public `HttpServer`
  constructor/destructor/`set_diagnostic_sink`/`start`/`run`/`stop`/`port`/`to_string`
  unchanged.
- Extract the low-level socket/epoll helpers into the existing
  `src/hub/http_transport.{hpp,cpp}` as free functions (`bind_listen_socket`,
  `capture_bound_port`, `create_epoll_set`, `register_poll_sources`, `accept_clients`
  template, `update_interest`, `flush_client_output`, `wait_epoll_events`);
  `HttpServer::Impl` keeps descriptor ownership, ordering, failure cleanup and the control
  loop while calling these helpers. Reuse existing `http_transport` listen parsing and
  `http_sse` helpers; keep `http_router`/`http_sse_hub` internal includes.
- Move code by responsibility with same constants/order/locks/no exceptions; target
  `http_server.cpp` ≤ 400 lines (Impl ≤ 350), `http_router.cpp` ≤ 350, `http_sse_hub.cpp`
  ≤ 300; all functions CCN ≤ 12 (hard 15), no new `#include` of forbidden module headers
  (hub rank 7 may include lower; keep existing dependencies `core`, `exec`, own module, and
  private `Threads`).
- No changes to `include/nexigen/hub/http_server.hpp` public API; internal headers under
  `src/hub/` are private source files not installed or counted in `include/nexigen/`.

### D4. Metadata, tests, docs and facts

- `tests/CMakeLists.txt`: add `hub/http_routes_test.cpp` and `hub/http_sse_hub_test.cpp` to
  `nexigen_hub_tests` source list; add `target_include_directories(nexigen_hub_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/src/hub)` so internal headers are testable without installing them;
  `tests/hub/main.cpp`: declare/call `run_hub_http_internals_suites()`; each new test file
  implements its `run_suite(...)` cases (same `NX_CHECK` harness and fixtures; no new CTest
  test name). Existing `http_server_test.cpp` stays behavior oracle; no assertion weakening.
- Budgets/config metadata: `quality/build-budget.tsv` lower `header_ratio` ceiling from
  `1.485` to measured `1.477` (567/384 = 1.4766, tolerance 1e-3; shrink-only change, `adr`
  stays `-`; ADR 0052 records the ratio consequence); `tests/quality/fixtures/configure-
  baseline-{com,nocom}.tsv` update the `nexigen_hub SOURCES` row to include sorted
  `http_router.cpp,http_sse_hub.cpp` (exact list from fresh configure dump) and verify
  `nexigen_configure_equivalence` in both modes; `quality/traceability.tsv` update
  `hub/http-api` note (same test identifiers `nexigen_hub_tests...`).
- ADR 0052 `docs/adr/0052-hub-http-server-decompose.md` records context (854-line
  `http_server.cpp`, Impl 756, partial `http_transport`/`http_sse` extraction, P3-30), decisions
  D1–D3, seam API boundaries/no-socket rule, before/after line/CCN/coverage/source_cpp/
  header_ratio metrics, behavior-preservation evidence, risks and rejected alternatives
  (single-file class-only split, moving to glue headers/public headers, new CTest target).
- Docs/TODO: update `docs/architecture.md` hub section bullet to name the internal
  `http_router`/`http_sse_hub`/transport seams (no diagram edge change); update
  `docs/agents/architecture-rules.md` refinement log for rule 7.2 large-TU decomposition (if
  wording appropriate); mark `TODO.md` P3-30 `[x]` with actual line/coverage/test outcome and
  update the stale `decompose-exec` follow-up sentence that still lists P3-30 as open; add
  `CHANGELOG.md` entry; sync `hub/http-api` spec delta on archive (one new requirement +3
  scenarios).
- Expected facts after archive: `requirements 1505 -> 1506`, `scenarios 4292 -> 4295`,
  `adrs 50 -> 51`, `archived_changes 318 -> 319`, `source_cpp 247 -> 249`; headers
  `617` (`567` public + `50` detail), modules `19`, capabilities `196`, targets/edges
  unchanged. Run `check_architecture_docs.py --root . --write` after archive (and after
  adding new `.cpp` if checking during implementation) verifying only expected cells; second
  `--write`/check mode clean.

### D5. Verification and archive

- Targeted: compile and run `nexigen_hub_tests` (existing + new internal suites),
  `nexigen_hub_cli_tests` when `NEXIGEN_BUILD_TOOLS=ON`, `nexigen_configure_equivalence` both
  modes, `nexigen_rtti_gate` both modes, packaging smoke (header/install unchanged but verify),
  `check_header_closure`, `check_build_budget` (lowered ratio), `check_public_surface` (567),
  `check_layering`/`check_link_graph` (19/68/32, 0 baseline), `check_complexity` (CCN ≤ 15),
  `check_json_free`, `check_header_prints`, `scripts/run-quality-gates.sh`.
- Coverage: run `scripts/validate.sh --tier coverage` and `--tier coverage-com --j 64`
  sequentially with `-j 64`; require hub coverage ≥ 97.0 floor (measured/ratchet unchanged),
  new hub files/line count; add seam tests if needed to hold the floor; don't lower ratchet.
- Full required verification: compile and pass 100% of unit/integration/CLI tests under
  Debug, Release (`-O3 -march=native -flto` with latency gates), TSan
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`, including
  COM and COM-free configurations, via `scripts/run-test-matrix.sh -j 64` on the final tree
  (all eight cells sequentially, no concurrent heavy jobs). Record tested revision/date/host/
  command/environment, per-cell configure/build/ctest wall times, passed/failed/skipped with
  named skips, all eight `PASS` and zero failures in `design.md` "Recorded evidence" and
  `CHANGELOG.md`; never commit generated logs/summary.
- Final: inspect `git diff --name-status` planned files only (no `include/` changes/no new
  public headers/no target graph changes); `openspec validate hub-http-server-decompose
  --strict`; `graphify update .`; archive; facts `--write` and idempotence/check mode;
  `openspec validate --archived --strict` marks `2026-12-18-hub-http-server-decompose` valid
  (frozen older incomplete archives untouched).

## Risks / Trade-offs

- **Behavior drift in subtle HTTP/SSE edge cases** (header/request limits, 400/404/405,
  URL-decoding, `last-event-id` case/whitespace/ignored invalid cursor, replay snapshot/gap
  ordering, tree revisions, heartbeat interval, slow-client close, `send("0\r\n\r\n")` on
  chunked close, epoll read/write interest). → Move logic verbatim; keep raw-socket
  `http_server_test.cpp` cases unchanged and add seam unit tests covering each decision;
  verify with sanitizer/TSan/ASan matrix and coverage.
- **Internal headers accidentally installed/public or counted in module header budget.**
  → Put `.hpp` files under `src/hub/` (not `include/nexigen/`), keep them out of file sets/
  install; verify `check_public_surface`, `check_header_closure`, `check_link_graph`,
  `check_layering`; only test target gets private `src/hub` include path.
- **Coverage dilution from new hub `.cpp` files.** `coverage.module hub 97.0` is a hard floor
  with no lowering without ADR; new files must be well-covered by seam unit tests + existing
  socket tests. → Add focused tests for every new function/branch (including error/overflow/
  tree/heartbeat paths) and run both coverage tiers; do not lower floor/report-only.
- **`source_cpp`/`header_ratio`/configure fixture churn.** Two new `.cpp` files change
  `source_cpp` 247→249, ratio 1.484→1.477 and `nexigen_hub` SOURCES fixture rows. → Update
  ratio ceiling downward per `check_build_budget` shrink-only rule (no ADR relaxation
  needed), regenerate/verify both configure fixtures and document in ADR 0052; facts refresh
  after archive as listed.
- **Test build/link private include path leaks into installed surface or other modules.** →
  Only `nexigen_hub_tests` receives private `src/hub` include; `nexigen_hub` public include
  dirs unchanged; installed headers smoke still compiles.
- **Full matrix runtime cost and P3-30 scope creep.** → Run matrix sequentially on quiet
  host with `-j 64`; keep change confined to hub HTTP internals/tests/docs/metadata; do not
  alter other modules or feature work.

## Verification

- New/updated internal unit tests (`http_routes_test.cpp`, `http_sse_hub_test.cpp`) plus
  existing raw-socket `http_server_test.cpp` all pass via `nexigen_hub_tests`; hub CLI tests
  pass when tools built; behavior/JSON/SSE/assets/status/headers identical.
- `http_server.cpp` ≤ 400 lines (from 854), `http_router.cpp` ≤ 350, `http_sse_hub.cpp`
  ≤ 300, every hub function CCN ≤ 15 (target 12); `source_cpp 249`, `header_ratio` ceiling
  `1.477`, headers `617`/`567`/`50`, modules `19`/edges `68`/targets `32` unchanged; hub
  coverage ≥ 97.0 in both coverage tiers.
- Full ordered `scripts/run-test-matrix.sh -j 64`: eight cells `PASS`, zero failed, named
  skips recorded, evidence in `design.md`/`CHANGELOG.md`; static gates and
  `openspec validate hub-http-server-decompose --strict` green; after archive facts show
  `requirements 1505 -> 1506`, `scenarios 4292 -> 4295`, `adrs 50 -> 51`,
  `archived_changes 318 -> 319`, `source_cpp 247 -> 249` with no header/module/edge/target
  changes.

## Recorded evidence

Targeted verification (2026-12-18, host `v86e9-algo`, clean `HEAD`
`ddb4c1f9dd301fac7d3ca0fc416ccdb930a6ebcc` plus the applied change working tree):

- Debug COM-free (`build-verify`): `nexigen_hub_tests` passed (1130 checks, 0 failed,
  18.76 s) including new `http_routes` (114 checks) and `http_sse_hub` (148 checks) suites;
  `nexigen_hub_cli_tests` passed; targeted CTest `12/12` passed
  (`nexigen_configure_equivalence`, complexity/layering/link-graph/json-free/header-closure/
  build-budget/header-prints/public-surface/RTTI gates).
- COM (`build-release-com`, reconfigured from the final tree): `nexigen_hub_tests`,
  `nexigen_hub_cli_tests`, `nexigen_configure_equivalence` and `nexigen_rtti_gate` passed
  (`4/4`); both configure-equivalence fixtures match canonical COM/COM-free configure output.
- Packaging smoke (`tests/packaging/smoke_test.sh`) passed in COM-free and COM modes
  (installed public headers compile standalone, consumers link and run; COM-gated consumers
  skipped in COM-free).
- Static gates: `scripts/run-quality-gates.sh` green (complexity, naming, result-value,
  safety traceability, ratchet, flake policy, traceability 196 capabilities, vocabulary 338,
  build budget `header_ratio 1.477` = 567 headers / 384 cpp, definitions-support 9,
  layering 0 baseline, architecture docs, detail privacy, link graph 32 targets/19 modules,
  json-free, header closure 24, com dependencies, header prints, public surface 567,
  module namespace, viewer duplication, RTTI policy 1170 files, json-free cycles, scenario
  map, JSON field vocabulary); `check_complexity.py --threshold 12` clean on all touched hub
  files; `check_architecture_docs.py --root .` clean after `--write`; `check_traceability.py`,
  `check_vocabulary.py` and `check_ratchet.py` pass.
- Coverage (both tiers, sequential with `-j 64`):
  - COM-free `scripts/validate.sh --tier coverage`: green, 50/50 tests, 522 s coverage
    build+test step; `hub` **97.5%** (1546/1586 lines, 849/938 branches = 90.5%);
    total 95.7% (27711/28952 lines, 15616/18596 branches = 84.0%).
  - COM `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
    scripts/validate.sh --tier coverage-com --j 64`: green, 129/129 tests; `hub` **97.5%**
    (1546/1586 lines, 849/938 branches = 90.5%); total 95.1% (39725/41770 lines,
    21476/25971 branches = 82.7%). Hub floor 97.0 unchanged and held in both tiers.
- Full eight-cell matrix (task 3.3), run on 2026-12-18 on `v86e9-algo` at `HEAD`
  `ddb4c1f9dd301fac7d3ca0fc416ccdb930a6ebcc` plus the applied change working tree with
  `NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src
  scripts/run-test-matrix.sh -j 64`. All eight cells `PASS`, exit 0, zero failed tests, no
  omitted cell; sum of cell wall times 2424 s (40 m 24 s). Per-cell results
  (configure/build/ctest wall seconds; totals / passed / failed / skipped):

| Cell | Configure | Build | CTest | Wall | Total | Passed | Failed | Skipped |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| debug-nocom | 0.2 | 8.5 | 102.0 | 111 | 126 | 124 | 0 | 2 |
| debug-com | 0.3 | 8.1 | 289.8 | 298 | 230 | 229 | 0 | 1 |
| release-nocom | 0.3 | 7.9 | 94.6 | 103 | 126 | 124 | 0 | 2 |
| release-com | 0.4 | 8.1 | 261.9 | 270 | 230 | 229 | 0 | 1 |
| tsan-nocom | 0.3 | 9.9 | 313.0 | 323 | 126 | 124 | 0 | 2 |
| tsan-com | 0.4 | 10.0 | 505.1 | 516 | 230 | 229 | 0 | 1 |
| asan-nocom | 0.2 | 9.9 | 316.5 | 327 | 126 | 124 | 0 | 2 |
| asan-com | 0.3 | 10.4 | 465.3 | 476 | 230 | 229 | 0 | 1 |

Named skips: COM-free cells skip `can_vcan_smoke` and `nexigen_install_surface_test`; COM
cells skip `can_vcan_smoke`. No generated matrix logs or summary are committed.
