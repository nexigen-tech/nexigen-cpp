# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD aac06839` (`2027-01-01`):
facts `18/534/480/54/276/22/251/1928/5931/141/436`, ledger 2,387 rows,
`header_ratio` ceiling `0.9339` (480 public headers / 514 `.cpp` under
`src/` + `tools/`), matrix 8/8 PASS (193 non-COM / 343 COM tests), coverage
tools 94.2% lines / 81.2% branches (non-COM) and 94.0% / 79.4% (COM).

The selection threshold is **non-generated production tool `.cpp` files over
1,300 lines**. Exactly six files qualify:

| File | Lines | Mixed responsibilities |
|---|---:|---|
| `tools/nexigen-phmd/main.cpp` | 2,259 | CLI/options, shared session/metrics/telemetry state, metric registration, status/health/watchdog publication, recovery/claim/lifecycle/ack/recorder drains, fault storage, event/telemetry setup, WaitSet loop, main |
| `tools/nexigen-observe/src/live/live_model.cpp` | 2,019 | proc/cgroup/rlimit/scheduling helpers, offline/session/log ingestion, `LiveModel` ingest/refresh/liveness, JSON API views |
| `tools/nexigen-probe/src/probe_service.cpp` | 1,854 | `ProbeService::Impl` state, endpoint/socket/poll/hello handling, request dispatch/payload builders, source loops, lifecycle/initialization/placement/test hooks |
| `tools/probe-protocol/src/probe_codec.cpp` | 1,451 | primitive byte/char helpers and all protocol/control/sample/offline codecs in one TU |
| `tools/nexigen-recd/main.cpp` | 1,429 | option/config parsing, `Recorder` state/session writing/sync, log/metric/trace/schema/event drains, WaitSet wakeups, status/readiness, run/main |
| `tools/nexigen-observe/src/http/http_server.cpp` | 1,330 | HTTP parsing/routing/response/assets, SSE formatting/queue/broadcast/heartbeat, epoll/socket/TLS transport, client lifecycle |

Constraints that shape the approach:

- No behavior change: tool loops, WaitSet/poll ordering, wire bytes, JSON/HTTP/
  SSE output, CLI help/exit codes, logs, telemetry timing and error paths stay
  identical. Existing tests and the eight-cell matrix are the oracle.
- Tool-local headers live under `tools/<tool>/include` or private `src/`
  directories, never under `include/nexigen/`; public header budget remains
  480/534. No new module, schema, platform contract or install surface.
- `nexigen-probe` is the only registered privileged tool (`NEXIGEN_BUILD_PROBE=OFF`
  default): read-only scans, exact capability token set
  `CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE`, no `include/nexigen/`
  references/install entries in its CMake, no `CAP_*` token drift.
- `tests/phm/phmd_internal_test.cpp` currently defines `main` to a helper name
  and textually includes `tools/nexigen-phmd/main.cpp`; `tests/tools/recd_internal_test.cpp`
  does the same for `tools/nexigen-recd/main.cpp`. `tests/recorder/recorder_telemetry_test.cpp`
  slices function blocks from `tools/nexigen-recd/main.cpp` by literal markers.
  All three must be migrated without weakening assertions or losing
  `@scenario` bindings.
- Adding tool `.cpp` files increases the denominator of `header_ratio`
  (480 / (514 + new tool units)); the ceiling is shrink-only and must be
  lowered to the measured truncated value with ADR 0143. `quality/ratchet.tsv`
  has a per-file floor `coverage.file tools/nexigen-phmd/main.cpp 85.0` and
  `cmake/tidy-baseline.tsv` has path-scoped findings on phmd/recd `main.cpp`;
  both need deliberate migration, never silent loss of floors/findings.
- `NEXIGEN_BUILD_PROBE` defaults `OFF`; its CMake/test targets are not in the
  default matrix cells, so probe verification needs an explicit Linux configure
  with `-DNEXIGEN_BUILD_PROBE=ON -DNEXIGEN_BUILD_TOOLS=ON` in addition to the
  canonical matrix. `nexigen-observe` defaults ON for Linux+COM+tools.
- A concurrent untracked active change `refresh-header-efficiency-evidence`
  exists in the workspace; do not edit or revert it, and compute archive facts
  against the actual baseline at closeout.
- Rule: `[Risk] → Mitigation`; no new concurrency primitive, layout, shard or
  atomic ordering is introduced by this change. Moved structs keep field
  order/types/`alignas(64)`/sizes byte-for-byte; no per-thread shard delta; all
  `std::atomic` operations keep their exact `memory_order` values and argument
  order.

## Goals / Non-Goals

**Goals:**

- Reduce all six tool monoliths to focused private translation units with
  cohesive responsibilities and reasonable line budgets (each extracted unit
  target ≤ ~700 lines; `phmd/main.cpp` and `recd/main.cpp` thin entry points
  ≤ ~300 lines) while preserving behavior and public/tool headers.
- Make internal tests build against private headers + shared implementation
  targets instead of textual `main.cpp` inclusion, and make source-inspection
  tests scan the split source set without weakening existing checks.
- Keep all existing test names, assertions, `@scenario` bindings, CLI/JSON/
  wire/HTTP contracts, privileged-probe guarantees and coverage/tidy/budget
  gates intact; lower only the shrink-only header-ratio ceiling and migrate
  the documented file-floor/tidy path bookkeeping with ADR 0143.

**Non-Goals:**

- No decomposition of tool files under 1,300 lines (next wave), no generated
  asset/descriptor splitting, no test-suite monolith splitting, no module or
  public API redesign, no new feature/flag/output/wire-format change.
- No new public/installed headers, no new module/layering row, no dependency
  change, no new concurrency/atomic/layout semantics.
- No threshold/coverage/test-cycle budget relaxation; no new CTest executable
  names unless strictly unavoidable (existing test targets are extended).

## Decisions

### D1 — Scope selection and shared decomposition rules

Use the six files over 1,300 lines listed in Context as the single change
scope; record the next-tier files (<1,300 lines) as follow-up candidates so
this change stays reviewable. Move bodies and comments verbatim into private
headers/sources under each tool directory; use named tool-private namespaces/
`detail` namespaces only where cross-TU declarations require linkage. Do not
change public/tool header APIs; where a private `Impl` type must be shared, put
its definition in a private header under the tool's `src/`/directory and keep
the public-facing header as-is. Keep `tools/CMakeLists.txt` and per-tool
CMake conditional options unchanged in spirit; only add source files/private
targets needed by the same tools. Keep every touched/new function at CCN ≤ 12
target (existing hard gate 15); extract a helper only when a moved body is over
target, without changing behavior.

### D2 — `nexigen-phmd`: private options/state/telemetry/supervision/runtime units

- `tools/nexigen-phmd/phmd_options.{hpp,cpp}`: `Options`, CLI parsing/usage,
  option scanning/defaults/environment resolution (lines ~111–299) moved
  verbatim; expose declarations in namespace `nexigen::tools::phmd` for the
  internal test.
- `tools/nexigen-phmd/phmd_state.hpp`: private shared state (`MonitoredProcess`,
  `Session`, `PhmMetrics`, `TelemetryRuntime`, watches, aliases, constants) and
  cross-TU function declarations; no layout changes to any struct.
- `tools/nexigen-phmd/phmd_telemetry.cpp`: log helpers, metric registration/
  counters/gauges, telemetry sink/spool/event producer setup, telemetry/watch
  polling and metrics harvest (~lines 753–1064 and 1862–1936/2144 placement).
- `tools/nexigen-phmd/phmd_supervision.cpp`: status snapshot configure/publish,
  health drain, watchdog/recovery/ack/lifecycle/claim/recorder event handling,
  fault storage open/poll/apply recovery (~lines 475–746, 1304–1860).
- `tools/nexigen-phmd/phmd_runtime.cpp`: bootstrap/init, open node/waitset/
  monitors, main placement, audit loop (`run_loop`), shutdown, `run_phmd`
  (~lines 2027–2259 plus helpers ~1150–1292).
- `tools/nexigen-phmd/main.cpp`: `stop_handler`/`main()` only (thin entry;
  exact remaining lines recorded in ADR 0143).
- Add a tool-private static target (for example `nexigen_phmd_runtime`) built
  from the non-main private sources plus the needed link libraries; link both
  `nexigen-phmd` and `nexigen_phmd_internal_tests` to it. Update
  `tests/phm/phmd_internal_test.cpp` to include the private headers and call
  the same helpers; preserve every existing check/name/timeout/mutual-exclusion
  and `@scenario` binding. No installed headers or public CMake interface.
- **Alternative rejected:** keep a single `main.cpp` that `#include`s `.cpp`
  fragments — does not create real TU boundaries or compile/coverage benefits;
  duplicate source lists in the internal test — diverges builds and slows
  test compilation; moving helpers into a library module — violates tool-local
  boundary and public-surface budget.

### D3 — `nexigen-observe/live_model.cpp`: scheduling/offline/views seams

Split within the existing `nexigen_observe_live` static library under
`tools/nexigen-observe/src/live/`:

- `live_model_proc.{hpp,cpp}`: `now_mono_raw`, proc/cgroup/rlimit/scheduling/
  priority helpers and `build_scheduling_row` (lines ~20–591), in private
  `detail` namespace; expose declarations needed by the model.
- `live_model_offline.{hpp,cpp}`: offline app/metric loading, context files,
  offline metric views, session metadata and log/session history helpers
  (~lines 663–825, 1626–1976) in private `detail` namespace.
- `live_model_views.{hpp,cpp}`: JSON view method definitions
  (`sources_json`, `sm_groups_json`, `overview_json`, `health_json`,
  `host_json`, `suites_json`, `suite_json`, `app_section_json`, `app_json`,
  `scheduling_json`, `logs_json`, `sessions_json`, `session_json`,
  `session_history_json`, `metrics_json`, `metric_series_json`,
  `observe_logs_json`); they are already declared in
  `include/nexigen/observe/live_model.hpp`, so that header remains unchanged
  unless a missing private declaration is required (no public signature change).
- `live_model.cpp`: constructor/configure_context, ingest_* methods,
  liveness/degradation/app/source recomputation and `refresh` (~remaining
  core ~600–800 lines).
- Add the new `.cpp` files to `nexigen_observe_live`; update configure-baseline
  `SOURCES` row. Existing `nexigen_observe_live_tests`, collector/model/http/
  schema/TLS/guard suites remain the oracle; add focused tests only for pure
  moved helpers in existing `live_test.cpp`/`model_test.cpp` if needed to keep
  coverage, never change CTest names.

### D4 — `nexigen-probe/probe_service.cpp`: endpoint/dispatch/lifecycle seams

- `tools/nexigen-probe/src/probe_service_impl.hpp`: private `ProbeService::Impl`
  definition (currently lines ~197–739) plus shared small types/constants and
  private method declarations; put the file under `src/` so the tool's
  `include/nexigen/tools/probe/` surface is unchanged and no `include/nexigen/`
  repository header is referenced in its CMake.
- `probe_service_endpoint.cpp`: endpoint path validation/prepare/cleanup,
  startup flag wait, endpoint loop, accepts/poll/events, session tick/flush,
  datagram receive/read, hello handling, direct error send.
- `probe_service_dispatch.cpp`: payload builders (catalog/clients/values),
  request handlers (subscribe/bye/status/list_metrics/list_clients/values/
  resync/request), source tick/thread entry, dispatcher loop/thread entry.
- `probe_service_lifecycle.cpp`: service storage allocation, token load,
  source init/blocking/publish, source-loop config, placement, thread spawn/
  startup wait, lifecycle publication, public `initialize`/`start`/
  `stop_and_join`/accessors and test hooks.
- `probe_service.cpp`: constructor/destructor and any remaining shared
  method/helpers; each unit target ≤ ~700 lines.
- Add files to existing `nexigen_probe_service` static target; `probe_service.hpp`
  public class remains identical. Preserve all atomic memory orders and poll/
  loop ordering exactly. Verify with `check_privileged_tools.py --root . --report`
  and probe tests (explicit `-DNEXIGEN_BUILD_PROBE=ON -DNEXIGEN_BUILD_TOOLS=ON`
  build): no capability-token change, no banned read-only tokens, no
  `include/nexigen/` CMake references, no install changes, tests still in
  `tools/nexigen-probe/tests/`.

### D5 — `nexigen-recd/main.cpp`: options/recorder/transport seams and test migration

- `tools/nexigen-recd/recd_options.{hpp,cpp}`: `Options` alias/flag parsing/
  usage/`apply` helpers (~lines 67–369), named namespace for internal test.
- `tools/nexigen-recd/recd_recorder.{hpp,cpp}`: `Recorder` class and session/
  writer/sync helpers (~lines 370–748, 1064–1128).
- `tools/nexigen-recd/recd_transport.{hpp,cpp}`: log/metric/trace/schema/event
  drains, event subscribers/wakeups, `FrameServices`/`StatusChannel`, readiness
  and runtime logging (~lines 749–1063, 1129–1318).
- `tools/nexigen-recd/main.cpp`: `run`/`main` glue (~lines 1319–end) + signal
  handler; ≤ ~300 lines.
- Provide a tool-private runtime static target (for example
  `nexigen_recd_runtime`) linked by `nexigen-recd` and
  `nexigen_recd_internal_tests`; update `tests/tools/recd_internal_test.cpp`
  to include private headers and call the same option/helper functions.
- Update `tests/recorder/recorder_telemetry_test.cpp` source-inspection helper
  to read the new private source set (for example a deterministic concatenation
  of `tools/nexigen-recd/recd_*.cpp` and `main.cpp`, or scan each file while
  preserving every searched marker/slice assertion); keep all `@scenario`
  annotations on the same test assertions and owners. Do not change
  CTest names/timeouts/labels/assertions except the source-path plumbing.
- Existing `nexigen_recd_internal_tests`, `nexigen_recorder_tests`,
  `nexigen_recd_cli`, `nexigen_recd_smoke`, `nexigen_recd_ready`,
  `nexigen_recd_schema_smoke`, `nexigen_recd_video_smoke` and full matrix are
  the behavior oracle; run them explicitly.

### D6 — `probe-protocol/probe_codec.cpp`: private utility header + family codecs

- `tools/probe-protocol/src/probe_codec_util.hpp`: private (source-local)
  little-endian put/get, char-array, enum-validity and shared struct codec
  helper templates moved from the anonymous namespace; no installed/tool-header
  change.
- Split public codec definitions (all already declared in unchanged
  `probe_codec.hpp`) by protocol family:
  - `probe_codec_frame.cpp`: frame header/frame encode/decode and frame-size
    bounds;
  - `probe_codec_protocol.cpp`: protocol version, hello/hello_ack, request,
    response, source health, placement and resource-limits codecs;
  - `probe_codec_metrics.cpp`: series labels, gap marker, series envelope,
    batch, metric catalog entry/catalog, metric value, value snapshot, client
    status/list and health status as categorized by the header sections;
  - `probe_codec_offline.cpp`: offline snapshot header/record header codecs.
- Add files to `nexigen_probe_protocol`; keep exact little-endian bytes,
  validation order/error codes and `noexcept` signatures. Existing
  `nexigen_probe_protocol_tests`, probe core/service/cli tests and bridge
  consumers remain the oracle; update configure-baseline `SOURCES` row and
  add focused tests in the existing protocol test binary only if a moved
  branch loses coverage.

### D7 — `nexigen-observe/http/http_server.cpp`: router/SSE/transport seams

- `tools/nexigen-observe/src/http/observe_http_router.{hpp,cpp}`: request-line/
  query/header parsing, route classification, basic/log/suite/session/metric/
  asset/error handlers, response/header formatting and `HttpTestResponse`
  dispatch seam — no sockets, TLS, epoll or client-buffer ownership.
- `observe_http_sse.{hpp,cpp}`: SSE event formatting, queue drain, heartbeat
  formatting and slow-client/resync decision helpers operating on caller-
  provided state/output; keep existing `sse_queue`/`sse_event_type` ownership.
- `observe_http_transport.{hpp,cpp}`: bind/listen/TLS accept, epoll setup and
  fd read/write/close helpers; `ObserveHttpServer::Impl` retains all client
  ownership, timers, ordering, output bounding, SSE client count and failure
  cleanup. Keep `NEXIGEN_OBSERVE_HAS_TLS` conditional compilation working with
  OpenSSL present/absent.
- Keep `ObserveHttpServer` public declaration in `http_server.hpp` unchanged
  (no public/tool API drift); private definitions live under `src/http/`.
- Add units to `nexigen_observe_http`; update configure baseline fixtures for
  both modes where present. Existing `nexigen_observe_http_tests`, model/
  live/collector/build-contract/guard/TLS/readonly tests remain the oracle;
  preserve exact HTTP/SSE bytes, status codes, security headers, limits
  (4 KiB request line/8 KiB headers/2 KiB URL/32 clients/8 SSE/64 KiB output),
  heartbeat 15 s and shutdown semantics.

### D8 — Build, test, budget and coverage mechanics

- **CMake/targets:** add new `.cpp` to existing static libraries
  (`nexigen_observe_live`, `nexigen_probe_service`, `nexigen_probe_protocol`,
  `nexigen_observe_http`) and introduce only the two tool-private runtime
  static libraries for phmd/recd if needed to share implementation with
  internal tests. They are `STATIC`, not installed, no public include
  directories installed, linked `PRIVATE`. Update
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` for changed
  `SOURCES` rows and any new target rows; verify `nexigen_configure_equivalence`
  in both modes.
- **Header ratio/build budget:** for each new tool `.cpp` the denominator of
  `header_ratio` increases (480 / 514 → measured); lower the shrink-only
  ceiling in `quality/build-budget.tsv` to the exact truncated measured value
  with ADR 0143 referenced in the governing docs/tasks; never raise any other
  budget row.
- **Coverage:** preserve both coverage tiers, module floors, totals and branch
  floors. Measure line/branch coverage for the new files; keep combined tools
  coverage at or above current levels. Migrate the single
  `coverage.file tools/nexigen-phmd/main.cpp 85.0` row intentionally: either
  keep the row only if the thin file meets 85% or retire/retarget it with ADR
  0143 containing the exact literal `coverage.file tools/nexigen-phmd/main.cpp`
  and re-anchor the equivalent floor on the extracted core file/target; record
  measured lines/branches and never lower module/total floors.
- **Tidy baseline:** map the existing `tools/nexigen-phmd/main.cpp` and
  `tools/nexigen-recd/main.cpp` counted rows to their new files after a real
  clang-tidy run; keep total production findings ≤ 20 and per-check/per-family
  counts identical or lower; no silent baseline deletion. Run
  `cmake/check_tidy.py --self-test` / relevant tidy gate and record the
  migration.
- **Test preservation:** no new CTest executable names unless unavoidable;
  extend existing tool test binaries for focused seam tests. Keep every
  pre-existing assertion/check/skip/order/timeout/label/mutual-exclusion and
  `@scenario` annotation. Source-inclusion/source-inspection updates are
  plumbing only.
- **Layout/concurrency rule:** moved structs keep their exact fields, layout,
  `alignas(64)` and `static_assert`s; no per-thread shard or capacity change;
  every `std::atomic` load/store/RMW/wait/notify keeps the exact
  `std::memory_order` and operand order; no new lock, allocation or copy on
  hot paths. Private headers only declare existing behavior; all functions
  meet CCN ≤ 12 target (hard gate 15) and `clang-format` clean.

### D9 — Evidence, docs and ADR records

Write ADR 0143 `docs/adr/0143-decompose-tool-monoliths.md` (Accepted
`2027-01-01`) recording the six-file baseline/after line counts, seam map,
test/coverage/configure/tidy evidence, rejected alternatives (single `#include`
fragments, helper library module, new UI/API abstractions, moving tests out of
place), and the exact coverage.file/tidy/budget migrations. Update
`docs/adr/README.md`, `CHANGELOG.md`, `docs/agents/architecture-rules.md`
refinement log (rule 7.2 large-TU split), active `docs/architecture.md`
tool/observability sections, and generated facts/quality summary; leave
archived records/historical entries untouched. Create `expected-facts.tsv` with
actual baseline/after facts (no spec/capability/scenario change; ADRs +1 and
archived_changes +1 at archive, recompute if the concurrent
`refresh-header-efficiency-evidence` change archived first). Archive closeout
updates facts, active docs, archive-fact corrections ledger and hardcoded
quality-test facts as required.

## Risks / Trade-offs

- **[Anonymous-namespace helpers become unreachable across TUs]** → Move
  shared state/declarations into one private header per tool; move bodies
  verbatim into one coherent namespace; internal tests include those headers
  and link the private runtime library; compile and run existing internal plus
  end-to-end suites after each tool.
- **[Source-inspection tests break or get weakened]** →
  `recorder_telemetry_test.cpp` scans the split source set via a deterministic
  helper preserving every slice/assertion/`@scenario`; never delete or relax a
  source check; review diff of the test against baseline.
- **[Moving code changes coverage or tidy baseline]** → Share the exact moved
  bodies, add focused tests only for gaps in existing test binaries, measure
  both coverage tiers; remap tidy findings after real clang-tidy run without
  increasing totals; migrate `coverage.file` floor via ADR 0143 exact literal.
- **[Privileged probe contract regresses]** → New files remain under
  `tools/nexigen-probe/src/`; run `check_privileged_tools.py --report`,
  `privileged_tools_gate_test.py`, explicit probe build/tests; verify exact
  capability set and no banned tokens/installs/include/nexigen CMake refs.
- **[Header-ratio/configure fixtures/CMake targets drift]** → Add only tool-
  private `.cpp` to existing targets plus private phmd/recd static libs; update
  both configure fixtures and `check_configure_baseline.py`; lower only
  `header_ratio` ceiling with ADR 0143.
- **[Hidden ordering/atomic/TLS/loop differences]** → Do not touch field
  layouts, atomic memory orders, poll/WaitSet ordering, 64 KiB output/TLS
  branches or heartbeat/limits; run full matrix, probe build, both coverage
  tiers, observe TLS/guard/readonly tests and targeted suites; no optimizer/
  behavior assertions relaxed.
- **[Concurrent active change in workspace]** →
  `refresh-header-efficiency-evidence` is independent; do not edit/revert it;
  compute facts/expected-facts against whichever change archives first and
  re-run facts/gates at closeout.
- **[Change becomes too broad]** → Six files >1,300 lines per strict threshold;
  implement tool-by-tool in separate task groups with per-tool gates and
  targeted test runs, leaving lower-line tool files for a follow-up wave.

## Migration Plan

1. Snapshot baseline line counts, test lists, configure fixtures, budgets,
   coverage/tidy evidence; create `expected-facts.tsv`; confirm baseline gates
   (excluding concurrent untracked change edits).
2. Land tool-private seams one tool at a time in dependency-safe order:
   `probe-protocol/probe_codec.cpp` → `nexigen-probe/probe_service.cpp` →
   `nexigen-observe` `live_model.cpp` / `http_server.cpp` → `nexigen-phmd` →
   `nexigen-recd` run the tool's targeted tests after each.
3. Migrate internal/source-inspection tests and CMake/configure fixtures;
   update build-budget `header_ratio`, coverage floors, tidy baseline with
   ADR 0143 as measured.
4. Add ADR 0143/docs/facts; run static gates, complexity/naming/result/RTTI/
   privileged/configure/tidy gates, explicit probe configure/tests,
   `scripts/validate.sh --tier ci --j 64`, both coverage tiers, full eight-cell
   matrix; verify zero failures and preserved behavior/coverage.
5. Archive change; closeout updates post-archive facts, active docs, ledger
   corrections and hardcoded quality-test facts; re-run strict validation and
   gates. Rollback is a normal revert (no data/schema/API migration).
