# Proposal

## Why

Prometheus/OpenMetrics exposition is no longer a platform requirement. All visualization will live in the platform observability application (`nexigen-observe`), which reads durable metrics history and status sources directly instead of scraping an external text endpoint. Keeping the Prometheus renderer, its double-buffered exposition snapshot, the metrics daemon HTTP server and its configuration fields leaves dead surface in the metrics module, removes a network listener from `nexigen-metricsd`, and forces future metrics work (notably bounded labels) to preserve Prometheus escaping and naming rules for no platform consumer.

The metrics daemon still has a useful role: it subscribes to `MetricFrame` traffic, aggregates the latest record per metric, and writes the quota-bounded JSON-lines history used by the platform observer. This change retires only Prometheus/OpenMetrics exposition and the daemon HTTP front; it does not remove the daemon or the durable history.

Baseline on current working tree
(`python3 cmake/check_architecture_docs.py --root . --show-facts`): 19 modules,
633 headers (575 public + 58 detail), 272 `src/` `.cpp`, 20 CLI tools, 206
capabilities, 1 634 requirements, 4 769 scenarios, 97 ADRs, 385 archived
changes; `quality/build-budget.tsv` records `public_headers` 575 and
`header_ratio` 1.363.

## What Changes

- **Retire the metrics Prometheus renderer and HTTP front.**
  - Delete `include/nexigen/metrics/detail/prometheus_render.hpp`,
    `src/metrics/prometheus_render.cpp`,
    `include/nexigen/metrics/detail/exposition_buffer.hpp`,
    `include/nexigen/metrics/detail/metric_http_server.hpp`, and
    `include/nexigen/metrics/detail/http_front.hpp`.
  - Remove those private headers from `src/metrics/CMakeLists.txt` and
    `src/metrics/com/CMakeLists.txt`; keep `core::http_parse` and its fuzz
    target because `nexigen-hub` still uses them.
- **Make `nexigen-metricsd` history-only.** Keep the `WaitSet` drain loop,
  `HistoryWriter` quotas, `metrics_history.jsonl`, and `--config` CLI. Remove
  `MetricAggregator` (its only consumer was the removed Prometheus renderer),
  HTTP includes, exposition rendering, HTTP startup and stop, and the HTTP
  branch of the startup banner; the daemon opens no network listener and
  exposes no Prometheus/OpenMetrics endpoint.
- **BREAKING config/API cleanup.** `MetricDaemonConfig` loses `bind_address`,
  `port`, `endpoint`, `enable_http`, and `http_thread`. Its JSON serialization
  emits only the remaining fields; removed HTTP keys in input JSON follow the
  existing unknown-field policy and are ignored. The remaining subscription,
  storage/quota, flush interval, capacity, and background affinity fields keep
  their behavior. No compatibility shim or replacement HTTP endpoint is added.
- **Spec deltas (net counts decrease).**
  - `metrics/metrics-daemon`: REMOVE `Daemon renders Prometheus text
    exposition`, `Prometheus labels and metadata`, `Daemon serves GET /metrics
    over HTTP`, `MetricsDaemon HTTP thread is configurable`, `Daemon aggregates
    the latest record per metric`, and `Aggregation capacity is explicit`
    (6 requirements / 17 scenarios); MODIFY history requirement/scenario set,
    configuration, and diagnostics; ADD explicit no-network/Prometheus and
    removed-HTTP-config-field scenarios. Capability moves from 10 requirements
    / 26 scenarios to **4 requirements / 11 scenarios**.
  - `examples/suite-2-apps`: MODIFY `Daemon configuration and debug level` so
    the metrics daemon configures JSON-lines history only (no Prometheus HTTP
    endpoint).
  - Main repository deltas: requirements **1 634 -> 1 628**, scenarios
    **4 769 -> 4 754**, capabilities unchanged **206**.
- **Tests, build metadata, and docs.**
  - Delete `tests/metrics/prometheus_render_test.cpp`; trim
    `tests/metrics/{daemon_components_test.cpp,metrics_daemon_test.cpp,metric_daemon_config_test.cpp,serialization_test.cpp}`,
    `tests/metrics/main.cpp`, and `tests/CMakeLists.txt` to history/config coverage;
    update metricsd shell tests to configs without HTTP fields and no scrape.
  - Refresh configure-equivalence fixtures and `cmake/tidy-baseline.tsv`
    (remove the deleted HTTP server row); replace the
    `src/metrics/prometheus_render.cpp` sample in
    `cmake/measure_build_budget.py` with a remaining metrics TU.
  - Update active docs and diagrams (`docs/metrics*.md`, `docs/articles/metrics.md`,
    `docs/articles/platform.md`, `docs/architecture.md`, `docs/project-*.md*`,
    `docs/thread-management.md`, `docs/low-latency-guide.md`, `README.md`,
    glossary, `docs/agents/quality-gates.md`, `CHANGELOG.md`) to remove the
    scrape endpoint and HTTP front; historical ADRs, archived changes and
    exploration snapshots stay untouched.
  - Record ADR 0100 for the retirement and the `header_ratio` ceiling move
    **1.363 -> 1.366** (one `src/` TU removed while `public_headers` stays
    575); `public_headers` is not raised. Delete the now-unused
    `detail/metric_aggregator.hpp` and its aggregation tests/spec
    requirements.
- **Observer alignment.** Update the active `nexigen-observe` planning
  artifacts to remove `/metrics`, Prometheus/OpenMetrics exposure, and the
  exporter task. The observer remains the single platform visualization tool;
  future bounded labels work does not need Prometheus escaping/naming rules.

## Capabilities

### New Capabilities

_None._

### Modified Capabilities

- `metrics/metrics-daemon`: remove Prometheus text rendering, Prometheus labels
  and metadata, `GET /metrics` HTTP service, configurable HTTP thread, and the
  dead latest-wins aggregation table; retain frame subscription/drain,
  JSON-lines history, configuration, and diagnostics with explicit
  no-HTTP/removed-field contract.
- `examples/suite-2-apps`: metrics daemon configuration uses JSON-lines history
  without a Prometheus HTTP endpoint.

## Impact

- **Performance, latency, memory:** no producer/hot-path change (0 ns, 0 bytes
  added); deletes cold-path rendering, a 2 MiB exposition buffer, the metricsd
  HTTP worker thread, and the unused latest-wins aggregator table. History
  cadence remains intact.
- **Code/build:** deletes 5 private headers and 1 `src/` translation unit;
  removes one public struct's HTTP fields (breaking config API); removes one
  `nexigen_metrics_com` private source; keeps all public header counts at 575
  and lowers `headers_total` 633 -> 628, `headers_detail` 58 -> 53,
  `source_cpp` 272 -> 271. `header_ratio` rises to **1.366** and needs ADR
  0099; no new target or module.
- **Tests/quality:** deletes one test TU and HTTP/socket/aggregation
  assertions; preserves metrics-daemon history/config coverage and all CTest
  entry names except the unit suite count shift; configure baseline fixtures,
  tidy baseline, scenario map/risk reason, build-budget sample,
  docs/architecture facts and glossary update. Coverage floors and ratchet
  thresholds do not decrease.
- **Specs/records:** 2 modified capabilities, no new capability; requirements
  1 634 -> 1 628; scenarios 4 769 -> 4 754; ADR 98 -> 99 (ADR 0100); archived
  changes 386 -> 387 at closeout. `quality/scenario-map.tsv` regenerated;
  scenario-map, traceability, ratchet, docs-link, architecture-docs,
  build-budget, public-surface, layering and header gates pass.
- **Gates:** `openspec validate retire-prometheus-exposition --strict`,
  `openspec validate --specs --strict`,
  `python3 cmake/check_build_budget.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `scripts/run-quality-gates.sh`, targeted metrics/metricsd tests, both
  coverage tiers, and the sequential eight-cell `scripts/run-test-matrix.sh
  -j 64` (never heavy jobs in parallel).

See amendment.md for successor archive fact corrections.
