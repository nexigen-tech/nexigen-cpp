# ADR 0100: Retire Prometheus exposition — history-only metrics daemon

- **Status:** Accepted
- **Date:** 2026-12-24
- **Change:** `retire-prometheus-exposition`
- **Specs:** `metrics/metrics-daemon`, `examples/suite-2-apps`
- **Decision:** Retire Prometheus/OpenMetrics exposition, the metrics daemon
  HTTP front and the dead latest-wins aggregator. `nexigen-metricsd` remains a
  history-only daemon that subscribes to `MetricFrame` traffic and writes the
  quota-bounded JSON-lines history for `nexigen-observe`. `MetricDaemonConfig`
  drops `bind_address`, `port`, `endpoint`, `enable_http` and `http_thread`;
  retired HTTP keys in input JSON are ignored and never serialized. The
  `header_ratio` ceiling moves **1.363 → 1.366** because one `src/` TU
  (`src/metrics/prometheus_render.cpp`) is removed while `public_headers`
  stays **575**.
- **Gates:** `openspec validate retire-prometheus-exposition --strict`,
  `openspec validate --specs --strict`, `scripts/run-quality-gates.sh`,
  `python3 cmake/check_build_budget.py --root .` and its self-test, targeted
  metrics/metricsd tests, configure-equivalence, both coverage tiers and the
  canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Follows:** ADR 0041, ADR 0098

## Context

Prometheus/OpenMetrics exposition is no longer a platform requirement. All
visualization belongs to the native `nexigen-observe` application, which reads
durable metrics history and status sources directly instead of scraping an
external text endpoint. Keeping the renderer, double-buffered exposition
snapshot, HTTP server and HTTP configuration fields leaves dead surface in the
metrics module, keeps a network listener in `nexigen-metricsd`, and forces
future bounded-label work to preserve Prometheus escaping and naming rules for
no platform consumer.

On the current baseline before this change: 19 modules, 633 headers (575
public + 58 detail), 272 `src/` `.cpp`, 20 CLI tools, 210 capabilities, 1 690
requirements, 4 963 scenarios, 98 ADRs and 387 archived changes;
`quality/build-budget.tsv` records `public_headers` 575 and `header_ratio`
1.363.

## Decision

### D1. Delete the Prometheus/HTTP internals

Delete `prometheus_render.{hpp,cpp}`, `exposition_buffer.hpp`,
`metric_http_server.hpp`, `http_front.hpp` and the now-unused
`metric_aggregator.hpp`. Remove their entries from
`src/metrics/CMakeLists.txt` and `src/metrics/com/CMakeLists.txt`. Keep
`core::http_parse` and its fuzz target because `nexigen-hub` still uses them.

### D2. Keep `nexigen-metricsd` as a history-only daemon

Keep `--config`, validation, the `Subscriber<MetricFrame>`/event-listener/
`WaitSet` drain loop, the flush interval timer, `max_metrics` frame-window/
subscriber capacity, `HistoryWriter` quotas, `metrics_history.jsonl`, shutdown
flush/`fsync` and clean SIGTERM/SIGINT stop. Remove `HttpFront`,
`ExpositionBuffer`, `MetricAggregator`, HTTP startup/stop, the HTTP banner
branch and exposition rendering. After the change the daemon opens no
network listener and exposes only the quota-bounded history file.

### D3. Remove HTTP configuration fields

Remove `bind_address`, `port`, `endpoint`, `enable_http` and `http_thread` from
`MetricDaemonConfig`, `to_string()`, validation, `to_json` and `from_json`.
Keep the non-throwing best-effort JSON policy: a config that still carries
retired HTTP keys parses the remaining fields and ignores the unknown keys.
Keep service-name, storage, quota, flush, capacity and `bg_cpu_affinity`
validation. `nexigen_metrics_com` loses the private `http_front.hpp` source
entry and exposes only its public COM configuration headers.

### D4. Reduce the spec and record the ratio move

`metrics/metrics-daemon` loses four Prometheus/HTTP requirements and two
aggregation requirements (6 requirements / 17 scenarios) and updates
history/config/diagnostics (4 requirements / 11 scenarios);
`examples/suite-2-apps` configures the metrics daemon with JSON-lines history
only. Main repository deltas: requirements 1 690 → 1 684, scenarios 4 963 →
4 948, capabilities 210 unchanged. Removing one `src/` TU moves
`header_ratio` 1.363 → **1.366** (`575/421`), while `public_headers` stays
575; no public header is added and no threshold or coverage floor is lowered.

## Rejected alternatives

- **Keep HTTP disabled by default.** Retains the renderer, exposition buffer,
  HTTP server, worker thread and configuration surface for no consumer.
- **Keep a separate exporter binary.** Adds a tool and duplicated transport /
  rendering surface; `nexigen-observe` already owns visualization.
- **Add Prometheus exposition in `nexigen-observe`.** Reintroduces the external
  scrape contract and Prometheus naming/escaping constraints into the observer.
- **Keep the latest-wins aggregation table.** Its only consumer was the
  removed renderer; history records the received window directly.

## Verification

- Static/spec gates: strict change and specs validation, build-budget,
  public-surface, architecture-docs, scenario-map, traceability, ratchet,
  docs-link, layering, detail-privacy, link-graph, definitions-support,
  header-closure, spec-consistency and `scripts/run-quality-gates.sh`.
- Fixture/equivalence checks: refreshed COM and COM-free configure baselines,
  stale tidy-baseline row removed, build-budget sample moved to
  `src/metrics/metric_daemon_config.cpp`, configure-equivalence gate green.
- Build/test checks: targeted metrics/metricsd tests in Debug and Release, both
  coverage tiers, and the sequential eight-cell test matrix in `-j 64` mode.
- Expected facts after archive: 19 modules, 628 headers (575 public + 53
  detail), 271 `src/` `.cpp`, 20 CLI tools, 210 capabilities, 1 684
  requirements, 4 948 scenarios, 99 ADRs, 388 archived changes,
  `header_ratio` 1.366.
