# Design

## Context

See `proposal.md` — Why. Baseline on current working tree
(`python3 cmake/check_architecture_docs.py --root . --show-facts`): 19 modules,
633 headers (575 public + 58 detail), 272 `src/` `.cpp`, 20 CLI tools, 206
capabilities, 1 634 requirements, 4 769 scenarios, 97 ADRs, 385 archived
changes; `quality/build-budget.tsv` records `public_headers` 575 and
`header_ratio` 1.363.

Prometheus/OpenMetrics support is spread across the metrics module and tooling:

- renderer: `include/nexigen/metrics/detail/prometheus_render.hpp`,
  `src/metrics/prometheus_render.cpp`;
- HTTP/exposition plumbing: `include/nexigen/metrics/detail/exposition_buffer.hpp`,
  `include/nexigen/metrics/detail/metric_http_server.hpp`,
  `include/nexigen/metrics/detail/http_front.hpp`;
- dead latest-wins cache: `include/nexigen/metrics/detail/metric_aggregator.hpp`
  (its only consumer was the removed Prometheus renderer; history records the
  received window directly);
- daemon config and runtime: `include/nexigen/metrics/metric_daemon_config.hpp`,
  `src/metrics/metric_daemon_config.cpp`, `tools/nexigen-metricsd/main.cpp`;
- tests and scripts: `tests/metrics/prometheus_render_test.cpp`,
  `tests/metrics/daemon_components_test.cpp`,
  `tests/metrics/metrics_daemon_test.cpp`,
  `tests/metrics/metric_daemon_config_test.cpp`,
  `tests/metrics/serialization_test.cpp`, `tests/metrics/main.cpp`,
  `tests/CMakeLists.txt`, `tools/nexigen-metricsd/{cli_test.sh,frames_test.sh,smoke_test.sh}`;
- docs and active planning artifacts: metrics articles/deep dives,
  `docs/architecture.md`, `README.md`, glossary, and the active
  `nexigen-observe` change (its `GET /metrics` exporter requirement/task).

`nexigen-metricsd` remains useful without Prometheus: it drains `MetricFrame`s
and writes the quota-bounded JSONL history consumed by `nexigen-observe`
read-through. The shared `core::http_parse` helpers stay because
`nexigen-hub` and the HTTP parser fuzz target use them.

## Goals / Non-Goals

**Goals:**

- Delete all Prometheus/OpenMetrics rendering, exposition buffering, HTTP
  serving, HTTP worker configuration, and the dead latest-wins aggregator from
  `nexigen::metrics` and `nexigen-metricsd`.
- Keep `nexigen-metricsd` frame-drain and quota-bounded JSON-lines history
  behavior, `--config`, `WaitSet` drain loop, and clean shutdown flush.
- Make `MetricDaemonConfig` and its JSON contract history-only; enumerate the
  removed fields in the spec and tests.
- Keep `nexigen-observe` as the sole platform visualization tool, with no
  `/metrics` route or Prometheus/OpenMetrics exporter in its planned surface.
- Remove one `src/` TU with an ADR-backed `header_ratio` ceiling update and no
  public-header addition, threshold lowering, or coverage-floor lowering.

**Non-Goals:**

- Do not remove `nexigen-metricsd`, `HistoryWriter`, or
  `metrics_history.jsonl`; do not change `MetricFrame` or metric recording.
- Do not add a replacement HTTP endpoint, TSDB, or Prometheus-compatible
  exporter in the observer; no control endpoint is added.
- Do not change `nexigen-hub` HTTP/SSE or `core::http_parse`/its fuzz target.
- Do not implement the observer, probe, metrics labels, or bridge changes here;
  the separate labels work uses the labels-free Prometheus scope and no longer
  needs Prometheus escaping/reserved-key constraints.
- Do not edit historical ADRs, archived changes, or saved explorations; update
  only active docs and active planning artifacts.

## Decisions

### D1. Delete Prometheus/HTTP internals and keep history serialization

Delete the six files listed in Context and remove them from
`src/metrics/CMakeLists.txt` (private header list) and
`src/metrics/com/CMakeLists.txt` (the private `http_front.hpp` source). Keep
`history_writer.hpp`, `metric_daemon_config.hpp`, `metric_frame.hpp`, and all
public metrics headers.

`MetricDaemonConfig` keeps:

- `service_name` (run-scoped default, ≤ 511 B),
- `storage_directory` (absolute, ≤ 511 B),
- `max_storage_mb`, `batch_flush_interval_ms`, `max_metrics`,
- `bg_cpu_affinity`.

Remove `bind_address`, `port`, `endpoint`, `enable_http`, and `http_thread`
from the struct, `to_string()`, `validate()`, `to_json`, and `from_json`.
`from_json` keeps its existing best-effort non-throwing behavior: a JSON file
that still carries retired HTTP keys parses the remaining fields, ignores the
unknown keys, and is not rejected (there is no diagnostic channel in this
config type). `validate()` rejects empty/oversized service names, empty/relative/oversized
storage directories, and invalid `bg_cpu_affinity` specs before any node,
subscriber, event listener, or history file is created. Remove the port clamp
helper from `src/metrics/metric_daemon_config.cpp`.

### D2. Keep `nexigen-metricsd` as history-only daemon

`tools/nexigen-metricsd/main.cpp` retains:

- `--config` loading/validation and startup banner reporting subscription
  service and history path;
- `Subscriber<MetricFrame>` + `EventListener` + `WaitSet` drain loop with
  interval timer (`batch_flush_interval_ms`, default 500 ms);
- window flush through `build_history_line`/`HistoryWriter` quotas, final
  flush + `fsync`, and SIGTERM/SIGINT clean stop.

Remove `HttpFront`/`ExpositionBuffer`/`MetricHttpServer`/`MetricAggregator`
includes and uses, `drain_frames` exposition render argument/call, aggregator
updates, HTTP startup/stop, and the HTTP banner branch. `max_metrics` remains
the bounded frame-window/subscriber capacity. After this change the daemon
opens no TCP/HTTP socket and exposes only `metrics_history.jsonl` under
`storage_directory`. Existing `history_writer` algorithm and history JSON
shape are unchanged; only `MetricDaemonConfig` serialization loses HTTP
fields.

### D3. Spec deltas

- `metrics/metrics-daemon`:
  - REMOVE `Daemon renders Prometheus text exposition` (4 scenarios) with
    reason/migration;
  - REMOVE `Prometheus labels and metadata` (2 scenarios);
  - REMOVE `Daemon serves GET /metrics over HTTP` (2 scenarios);
  - REMOVE `MetricsDaemon HTTP thread is configurable` (4 scenarios);
  - REMOVE `Daemon aggregates the latest record per metric` (2 scenarios) —
    the cache has no consumer;
  - REMOVE `Aggregation capacity is explicit` (3 scenarios) with
    reason/migration to `max_metrics` as frame-window/subscriber capacity;
  - MODIFY `Daemon writes a quota-bounded JSON-lines history` (add no
    HTTP/Prometheus surface sentence + `Daemon has no HTTP or Prometheus
    surface` scenario);
  - MODIFY `MetricsDaemon configuration` (remove HTTP fields and aggregation
    wording; startup and invalid-config scenarios updated to
    storage/subscriber/event-listener wording);
  - MODIFY `MetricsDaemon diagnostics` (remove HTTP endpoint from `to_string`
    and add `Removed HTTP fields are absent` scenario covering `to_json`
    absence and ignored retired input keys).
  - Result: 4 requirements / 11 scenarios (from 10 / 26).
- `examples/suite-2-apps`: MODIFY `Daemon configuration and debug level` to
  describe the metrics daemon with JSON-lines history only; scenarios unchanged.
- No capability Purpose in deltas for existing capabilities; directly update
  `openspec/specs/metrics/metrics-daemon/spec.md` Purpose to remove
  "exports Prometheus text" as part of the change (OpenSpec only applies delta
  Purpose for new capabilities, per the docs-truth precedent).

### D4. Tests, build metadata, quality gates

- Delete `tests/metrics/prometheus_render_test.cpp`; remove it from
  `tests/metrics/main.cpp` and `tests/CMakeLists.txt`.
- `tests/metrics/daemon_components_test.cpp`: keep history rotation tests;
  remove aggregation, socket/exposition/HTTP front tests and includes.
- `tests/metrics/metrics_daemon_test.cpp`: keep
  `MetricProvider -> Iceoryx2MetricSink -> subscriber -> HistoryWriter`
  end-to-end flow; remove aggregator and HTTP/exposition sections.
- `tests/metrics/metric_daemon_config_test.cpp`: keep JSON/string round-trip
  for remaining fields (including `bg_cpu_affinity`) and validation for
  service/storage/affinity; assert removed HTTP keys are not serialized and
  ignored on input. Bind the new scenario headings with `@scenario`.
- `tests/metrics/serialization_test.cpp`: replace the `port == 9100` hostile
  JSON check with a remaining config default check.
- `tools/nexigen-metricsd/{cli_test.sh,frames_test.sh,smoke_test.sh}`: write
  configs without HTTP fields; remove bind/endpoint rejection cases, port
  probing, and curl scrape; verify history creation, frame ingestion, and
  SIGTERM clean shutdown.
- Refresh `tests/quality/fixtures/configure-baseline-com.tsv` and
  `configure-baseline-nocom.tsv` by configuring canonical trees; remove the
  deleted `nexigen_metrics` source/header entries and `nexigen_metrics_com`
  `http_front.hpp` entry. Remove the stale
  `include/nexigen/metrics/detail/metric_http_server.hpp` row from
  `cmake/tidy-baseline.tsv`.
- `cmake/measure_build_budget.py`: replace
  `src/metrics/prometheus_render.cpp` in `SAMPLE` with
  `src/metrics/metric_daemon_config.cpp`; update current sample references in
  `docs/agents/quality-gates.md` (and any active docs naming the removed
  sample). Keep five calibrated sample paths; leave `incremental_p95_ms`
  report-only or refresh by measurement, never as a gate.
- Regenerate `quality/scenario-map.tsv` in write mode; update the
  `metrics/metrics-daemon` reason count in `quality/traceability-risk.tsv` if
  needed while keeping tier/floor **standard/0.0** unchanged; keep all
  ratchet gates and coverage floors unchanged (adding tests if the config/daemon
  coverage drops below modules metrics floor).

### D5. ADR, docs, and observer alignment

- Removing `src/metrics/prometheus_render.cpp` lowers the `src`+`tools` TU
  denominator by one while `public_headers` stays 575, so `header_ratio`
  moves **1.363 -> 1.366** (`575/421`). Add **ADR 0100** (Accepted,
  2026-12-24) recording the Prometheus retirement, retained history daemon,
  removed `MetricDaemonConfig` fields, rejected alternatives (keep HTTP
  disabled by default, keep a separate exporter binary, add Prometheus in
  observer), the 1.366 value, and verification. Update
  `quality/build-budget.tsv` `header_ratio` row to `1.366` with ADR 0100;
  `public_headers` stays 575. Update `docs/adr/README.md`.
- Update active docs: `docs/metrics.md`, `docs/metrics-rus.md`,
  `docs/metrics-deep-dive.md`, `docs/metrics-deep-dive-rus.md`,
  `docs/metrics-implementation-fragments.md`,
  `docs/metrics-deep-dive-implementation-fragments.md`,
  `docs/articles/metrics.md`, `docs/articles/platform.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` (and regenerated
  `.doc` if required), `docs/project-brief.md`, `docs/architecture.md`
  (tables/Mermaid: remove `Prometheus /metrics` edges and metricsd HTTP
  wording), `docs/thread-management.md` (remove metricsd HTTP thread row/
  startup-HTTP statement), `docs/low-latency-guide.md` (replace curl scrape),
  `README.md` (replace curl scrape), `GLOSSARY.md`/`GLOSSARY_RUS.md`
  (`nexigen-metricsd` history description), `CHANGELOG.md`, and any active
  docs currently naming removed files/fields. Leave historical ADRs, archived
  changes, and exploration files untouched.
- Update the active `nexigen-observe` change artifacts: remove `/metrics`
  and Prometheus/OpenMetrics from `proposal.md`, `design.md`, `tasks.md`,
  `observe/live-data` and `observe/http-api` specs; keep `GET /healthz`,
  JSON API/SSE, and embedded UI. Add verification that `GET /metrics` returns
  404 and no Prometheus/OpenMetrics text is produced. Record
  `retire-prometheus-exposition` as a prerequisite in the observer workflow.

### D6. Risks / rollback

- **Config compatibility:** removed HTTP keys are ignored silently as unknown
  JSON fields; this is a pre-release breaking change documented in ADR 0099,
  migration notes, and `MetricDaemonConfig` Doxygen. No compatibility alias
  fields remain.
- **Coverage drop:** deleting well-covered renderer/HTTP tests reduces the
  metrics module denominator; keep existing tests focused and run both
  coverage tiers. Do not lower `coverage.module metrics` or ratchet floors.
- **Active change drift:** `nexigen-observe` references Prometheus in its
  planned specs; update its artifacts in the same review so no active change
  re-plans the removed endpoint.
- **Rollback:** restore deleted files/config fields from git; no wire format
  or history JSON schema change, so recorded `metrics_history.jsonl` remains
  readable. Reverting restores the old HTTP listener fields but does not
  migrate any data.

## Migration Plan

1. Land `retire-prometheus-exposition` before implementing `nexigen-observe`
   and the pass-12 bounded-labels/bridge changes; observers and future labels
   should target a repository with no Prometheus renderer/HTTP config.
2. Implement library/daemon removals and update tests/scripts/fixtures; run
   targeted metrics and metricsd tests.
3. Update specs/docs/ADR/quality metadata and active `nexigen-observe`
   artifacts, then run the static gates and sequential full matrix/coverage
   tiers.
4. Archive after review; update expected facts/amendments, regenerate scenario
   map and docs facts, and run `graphify update .`.
