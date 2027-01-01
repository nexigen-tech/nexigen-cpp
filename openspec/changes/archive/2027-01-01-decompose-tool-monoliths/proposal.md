# Proposal

## Why

The remaining tool-side monoliths are the largest hand-written C++ translation
units outside generated assets: six non-generated production tool files exceed
1,300 lines — `tools/nexigen-phmd/main.cpp` (2,259), `tools/nexigen-observe/src/live/live_model.cpp`
(2,019), `tools/nexigen-probe/src/probe_service.cpp` (1,854),
`tools/probe-protocol/src/probe_codec.cpp` (1,451), `tools/nexigen-recd/main.cpp`
(1,429) and `tools/nexigen-observe/src/http/http_server.cpp` (1,330). Each
mixes several independent concerns (CLI/options, state, telemetry, transport,
routing/views, codecs) in one translation unit, making review, targeted unit
testing, coverage accounting and incremental compilation harder.

The tool test suites, privileged-probe contract and full Debug/Release/TSan/
ASan COM/COM-free matrix provide a strong behavior-preserving oracle. Decompose
these six files now, before more open-source/probe/observe features accumulate
in them, while keeping every public/tool header, CLI contract, wire format,
output byte and test identifier unchanged.

Baseline on clean `HEAD aac06839`: 18 modules, 534 headers (480 public + 54
`detail/`), 276 `src/` `.cpp`, 22 CLI tools, 251 capabilities, 1,928
requirements, 5,931 scenarios, 141 ADRs, 436 archived changes; `header_ratio`
ceiling `0.9339` (480 public headers / 514 `.cpp` under `src/` + `tools/`);
tool line coverage is 94.2% non-COM and 94.0% COM (branch 81.2% / 79.4%).
Only `quality/tidy-baseline.tsv` counts 20 production findings, including 22 on
`nexigen-phmd/main.cpp` and 14 on `nexigen-recd/main.cpp`.

## What Changes

- **`nexigen-phmd`** (`main.cpp` 2,259 lines): split the anonymous-namespace
  implementation into private `phmd_options.{hpp,cpp}`, `phmd_state.hpp`,
  `phmd_telemetry.cpp`, `phmd_supervision.cpp` and `phmd_runtime.cpp`; leave
  `main.cpp` as the thin entry point. Use a tool-private static runtime library
  (or equivalent shared source list) linked by both `nexigen-phmd` and
  `nexigen_phmd_internal_tests` so the internal test no longer includes
  `main.cpp`.
- **`nexigen-observe/live_model.cpp`** (2,019 lines): split proc/cgroup/rlimit
  scheduling helpers, offline/session/log helpers and JSON view methods into
  private `src/live/live_model_proc.{hpp,cpp}`,
  `live_model_offline.{hpp,cpp}` and `live_model_views.{hpp,cpp}` in the
  existing `nexigen_observe_live` target; keep `live_model.cpp` for core
  ingestion/state/liveness evaluation.
- **`nexigen-probe/probe_service.cpp`** (1,854 lines): move the `Impl` state to
  a private `probe_service_impl.hpp` and split method definitions into
  `probe_service_endpoint.cpp`, `probe_service_dispatch.cpp` and
  `probe_service_lifecycle.cpp` in the existing `nexigen_probe_service` target.
  Preserve the privileged-tool security contract: no installed headers,
  unchanged capability token set, no banned control/actuation tokens, read-only
  behavior and existing tests under `tools/nexigen-probe/tests/`.
- **`nexigen-recd/main.cpp`** (1,429 lines): split options, recorder/session
  state and transport/readiness helpers into private `recd_options.{hpp,cpp}`,
  `recd_recorder.{hpp,cpp}` and `recd_transport.{hpp,cpp}`; keep `main.cpp` for
  `run`/`main` glue. Provide a tool-private runtime library or shared source
  list for `nexigen_recd_internal_tests`; update the source-inspection test in
  `tests/recorder/recorder_telemetry_test.cpp` to read the new private source
  set while preserving every assertion and `@scenario` binding.
- **`probe-protocol/probe_codec.cpp`** (1,451 lines): extract shared primitive
  byte/char/struct helpers to private `src/probe_codec_util.hpp` and split
  public codec definitions by protocol family into private
  `probe_codec_frame.cpp`, `probe_codec_protocol.cpp`, `probe_codec_metrics.cpp`
  and `probe_codec_offline.cpp` in `nexigen_probe_protocol`; `probe_codec.hpp`
  remains unchanged.
- **`nexigen-observe/http/http_server.cpp`** (1,330 lines): split HTTP routing
  / request parsing / response construction, SSE formatting/drain helpers and
  socket/TLS/epoll transport helpers into private `src/http/` units while
  `ObserveHttpServer::Impl` retains ownership, ordering, output and failure
  semantics; `http_server.hpp` public API stays unchanged.
- **Build, tests, budgets and records:** add the new tool-private sources to
  existing targets (or tool-private static runtime targets for the phmd/recd
  internal tests); update configure-equivalence baseline fixtures in both
  COM/COM-free modes; lower the shrink-only `header_ratio` ceiling in
  `quality/build-budget.tsv` to the measured value (adding tool `.cpp` files
  changes only the denominator); migrate moved tidy-baseline paths without
  increasing finding counts; retire/retarget the
  `coverage.file tools/nexigen-phmd/main.cpp` floor with ADR 0143 while
  preserving/raising module coverage; update docs, ADR 0143 and archive facts.
- **Explicitly out of scope:** the next tier of tool files below 1,300 lines
  (`probe_types.cpp` 1,257, `probe_cli.cpp` 1,252, `nexigen-sm/main.cpp` 1,167,
  `nexigen-export/main.cpp` 1,089, `host_parsers_proc.cpp` 1,085,
  `bridge_runtime.cpp` 1,067 and smaller units) is deferred to a follow-up wave;
  no feature/behavior change, new CLI flags, output changes, new modules,
  public headers, schemas, contracts or test-suite redesign.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None — this is a behavior-preserving internal decomposition with
`.openspec.yaml` `skip_specs: true`; existing capability requirements and
scenarios remain unchanged.

## Impact

- **Performance/latency/memory:** zero hot-path, latency, allocation or
  runtime-behavior impact (`0 ns`, `0 bytes`); only translation-unit
  boundaries change. Tool loops, WaitSet handling, poll ordering, HTTP/SSE
  bytes, codec wire bytes, JSON output, placement and logging/telemetry timing
  remain identical; no new runtime dependencies or allocations are introduced.
  Rebuild time may improve locally from smaller compilation units, which is a
  development benefit and not a runtime claim.
- **Code/API:** new private `.cpp/.hpp` files only under existing
  `tools/nexigen-phmd`, `tools/nexigen-observe/src/{live,http}`,
  `tools/nexigen-probe/src`, `tools/probe-protocol/src` and
  `tools/nexigen-recd`; optional tool-private static runtime targets for
  phmd/recd are not installed and expose no installed/public headers. No
  `include/nexigen/` or `src/` production change, no new module, no public
  header count change (`480` public / `534` total), no schema/platform-contract
  change and no CLI/CTest identifier change.
- **Tests/build:** existing tool suites and `nexigen_phmd_internal_tests`,
  `nexigen_recd_internal_tests`, `nexigen_recorder_tests`,
  `nexigen_observe_*`, `nexigen_probe_*` remain the behavioral oracle; source
  inspection/inclusion tests are updated to the split files without weakening
  assertions or removing `@scenario` bindings. Configure-equivalence fixtures,
  `header_ratio` ceiling, tidy-baseline paths, coverage floors and quality
  docs/gates are updated with ADR 0143; no floor or budget is relaxed except
  the documented shrink-only file-floor migration.
- **Docs/records:** ADR 0143 + ADR index, CHANGELOG, active architecture/
  quality-gates/architecture-rules prose and generated facts; archive closeout
  updates ADRs/archived change counts and archive-fact corrections ledger.
  A concurrent untracked active change (`refresh-header-efficiency-evidence`)
  exists in the workspace; it is independent evidence refresh and must not be
  modified or reverted by this change.
