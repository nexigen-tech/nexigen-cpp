# Tasks

Build/test locally with `-j 64`; never run two heavy builds or test suites in parallel
(AGENTS.md). No retry masking, filters, lowered coverage/ratchet floors or skipped tests are
allowed. Update Doxygen/comments in any touched headers (public headers should remain
unchanged); no module/rank/edge/target or Mermaid graph changes are expected.

## 0. Baseline and seam inventory

- [x] 0.1 Record baseline metrics at current HEAD `ddb4c1f`: `src/hub/http_server.cpp` 854
  lines / Impl ~756, new target file sizes, hub functions with CCN, hub coverage 97.0 floor,
  `source_cpp` 247, `header_ratio` 1.485 (567/382), configure-baseline `nexigen_hub SOURCES`
  row, hub headers 14/total headers 617, `nexigen_hub_tests` suites and existing raw-socket
  contract cases. Confirm exact limits/constants and route/SSE cases to preserve.
- [x] 0.2 Confirm the planned internal seams and interfaces before editing: `src/hub/http_router.hpp`
  (request parsing/route classification/response construction/limits/SSE request descriptor,
  no sockets/clients), `src/hub/http_sse_hub.hpp` (SSE session/protocol/replay/live/heartbeat/
  close decisions over in-memory output, no epoll/sockets), and slim `http_server.cpp`
  (listener/epoll/clients/transport/run/public wrappers). Keep existing `http_transport` and
  `http_sse` helpers reused; no new headers under `include/nexigen/`.

## 1. Split HTTP server internals

- [x] 1.1 Create `src/hub/http_router.hpp` and `src/hub/http_router.cpp`: move shared HTTP
  limits/constants and request-line/target parsing, route classification, non-SSE handlers
  (`/api/health`, `/api/tree`, `/api/streams`, `/api/streams/<id>/recent`, embedded assets,
  `400`/`404`/`405`, keep-alive/response header formatting) and SSE request descriptor
  extraction out of `HttpServer::Impl`. Preserve exact JSON/asset/error bodies, URL-decode/
  query/limit rules, header casing/whitespace (`Last-Event-ID`), response headers and
  keep-alive semantics; no socket/epoll/client state, no new module includes beyond existing
  allowed dependencies; CCN ≤ 12 target (hard 15), file target ≤ 350 lines.
- [x] 1.2 Create `src/hub/http_sse_hub.hpp` and `src/hub/http_sse_hub.cpp`: move SSE session/
  protocol state and behavior out of `HttpServer::Impl` (start/open for stream/tree/all-stream,
  unknown-stream rejection, replay cursor from query/`Last-Event-ID`, snapshot_begin/end,
  replayed records/gaps, chunked frame appending via `http_sse` helpers, tree revision events,
  live `StreamManager::take` dispatch, heartbeat timing/last-heartbeat, subscriber register/
  unregister, overflow/slow-client close decision, output backpressure checks) over
  `Discovery&`/`StreamManager&` and an in-memory output sink/callback; no sockets/epoll/
  `send`/client fd state; return explicit close/keep decisions to transport; preserve exact
  frame bytes/order/timing semantics; CCN ≤ 12 target (hard 15), file target ≤ 300 lines.
- [x] 1.3 Slim `src/hub/http_server.cpp`: retain `HttpServer::Impl` transport/control loop
  (listener bind/capture, epoll/eventfd/inotify setup/registration, `clients` map with fd/
  input/output/close flags, accept/read/flush/close/update_interest, request buffer framing
  limits/draining, event dispatch, timers/rescan, live dispatch delegation, output draining,
  `run`) and public `HttpServer` wrappers unchanged; remove moved routing/SSE code and call
  router/SSE hub. Target `http_server.cpp` ≤ 400 lines (Impl ≤ 350), every function CCN ≤ 12
  target/hard 15; `include/nexigen/hub/http_server.hpp` public API unchanged; `src/hub/CMakeLists.txt`
  glob auto-includes new `.cpp` (no source-list edit there).

## 2. Tests, metrics, budgets and docs

- [x] 2.1 Add `tests/hub/http_routes_test.cpp` and `tests/hub/http_sse_hub_test.cpp` (same
  `NX_CHECK`/fixtures style) covering routing parsing/classification/response bytes for all
  routes/errors/limits/keep-alive/assets/recent/query/unknown-stream/SSE descriptor and SSE
  hub open/replay/cursor/snapshot/gaps/tree/live/heartbeat/overflow/close decisions with
  in-memory output (no sockets). Add both files to `nexigen_hub_tests` in
  `tests/CMakeLists.txt`, add private `target_include_directories(nexigen_hub_tests PRIVATE
  ${PROJECT_SOURCE_DIR}/src/hub)`, and declare/call `run_hub_http_internals_suites()` from
  `tests/hub/main.cpp`; keep existing `http_server_test.cpp` cases/assertions unchanged and
  CTest name `nexigen_hub_tests`. Update `quality/traceability.tsv` `hub/http-api` note if
  needed (same test identifiers).
- [x] 2.2 Update metadata/config: lower `quality/build-budget.tsv` `header_ratio` from 1.485
  to measured `1.477` (567 headers / 384 `.cpp` = 1.4766; shrink-only lowering, `adr` stays
  `-`); update `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` `nexigen_hub
  SOURCES` row with the two new `.cpp` names in actual configure order; verify
  `check_build_budget.py --root .` (no other budget change) and
  `nexigen_configure_equivalence` in both COM modes; verify headers remain `617` (`567`/`50`),
  module hub headers `14`, public surface `567`, modules/edges/targets `19/68/32`, zero
  layering/link baseline rows.
- [x] 2.3 Write `docs/adr/0052-hub-http-server-decompose.md` (Accepted, 2026-12-18) with
  context, D1–D3 seam decisions, before/after line/CCN/source_cpp/header_ratio/coverage
  evidence, behavior preservation/test evidence, risks and rejected alternatives. Update
  `docs/architecture.md` hub section to name the three internal seams; update
  `docs/agents/architecture-rules.md` refinement log for the large-TU split (rule 7.2) if
  appropriate; mark `TODO.md` P3-30 `[x]` with the outcome and update the stale
  `decompose-exec` follow-up sentence that still lists P3-30 as open; add `CHANGELOG.md`
  entry; ensure `hub/http-api` delta spec/content matches the final tree.

## 3. Verification, evidence and archive

- [x] 3.1 Run targeted verification: `nexigen_hub_tests` (existing + new internal suites),
  `nexigen_hub_cli_tests` when tools are enabled, `nexigen_configure_equivalence` both COM
  modes, `nexigen_rtti_gate` both modes, packaging smoke, `check_complexity.py`,
  `check_public_surface.py` (567), `check_header_closure.py`, `check_build_budget.py`,
  `check_layering.py`, `check_link_graph.py`, `check_json_free.py`,
  `check_header_prints.py`, `scripts/run-quality-gates.sh`, `check_architecture_docs.py
  --root .`, `check_traceability.py`, `check_vocabulary.py`, `check_ratchet.py`.
- [x] 3.2 Run both coverage tiers sequentially with `-j 64`: `scripts/validate.sh --tier
  coverage` and `scripts/validate.sh --tier coverage-com --j 64`; verify `hub` coverage stays
  ≥ 97.0 (ratchet unchanged) and add seam tests if a new branch/function needs coverage; do
  not lower any floor. Record `source_cpp 249`, `header_ratio` measured/ceiling and hub
  coverage numbers.
- [x] 3.3 Compile and pass 100% of unit/integration/CLI tests under Debug, Release
  (`-O3 -march=native -flto` with latency gates), TSan (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan
  (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`, including COM and COM-free configurations, via
  `scripts/run-test-matrix.sh -j 64` on the final tree (all eight cells sequentially, no
  concurrent heavy jobs). Record in `design.md` "Recorded evidence" the tested revision
  (`git rev-parse HEAD` plus applied change working-tree state), date/host, exact command and
  environment (`NEXIGEN_ICEORYX2_SOURCE_DIR` if set), per-cell configure/build/ctest wall
  times and passed/failed/skipped totals with named skips, all eight `PASS` and zero failures.
  If any cell is red, diagnose/fix root cause; never retry/filter/lower flags or thresholds.
  Do not commit generated logs/summary.
- [x] 3.4 Inspect `git diff --name-status` for planned files only (no `include/`, no new public
  headers/targets/module graph changes; `src/hub/http_server.cpp`, two new internal `.cpp`/`.hpp`
  files, tests, fixtures, build-budget, docs/ADR/TODO/CHANGELOG); run `openspec validate
  hub-http-server-decompose --strict`, `graphify update .`, archive the change, then
  `check_architecture_docs.py --root . --write`. Verify only expected facts cells change:
  `requirements 1505 -> 1506`, `scenarios 4292 -> 4295`, `adrs 50 -> 51`,
  `archived_changes 318 -> 319`, `source_cpp 247 -> 249`; headers `617` (`567`/`50`),
  modules `19`, capabilities `196`, targets/edges unchanged. Run `--write` again (no changes),
  check mode, and `openspec validate --archived --strict` shows
  `2026-12-18-hub-http-server-decompose` valid (frozen older incomplete archives untouched).

## Workflow follow-up

- Keep this change focused on P3-30 (`hub/http_server` internals); do not mix in GUI window
  decomposition or synchro header compile-surface work. After archive, P3-30 is closed and the
  next roadmap items are `synchro-header-compile-surface` and the GUI monoliths unless the
  measured hub/coverage results reveal a follow-up.
