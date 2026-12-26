# Tasks

Retirement of Prometheus/OpenMetrics exposition; no production hot-path change,
no new public header, no threshold/floor lowering, and no code removal outside
the declared metrics HTTP/renderer surface. Heavy builds/tests/coverage/matrix
must run sequentially with `-j 64`; never run heavy jobs concurrently
(AGENTS.md).

## 0. Baseline and inventory

- [x] 0.1 Confirm baseline facts with
  `python3 cmake/check_architecture_docs.py --root . --show-facts`:
  19 modules, 633 headers (575 public + 58 detail), 272 `src/` `.cpp`, 20 CLI
  tools, 206 capabilities, 1 634 requirements, 4 769 scenarios, 97 ADRs, 385
  archived changes; `quality/build-budget.tsv` `public_headers` 575 and
  `header_ratio` 1.363. Record all retired sites listed in `design.md`
  (renderer, exposition buffer, HTTP server/front, daemon config/main, tests,
  shell tests, configure fixtures, tidy baseline, build-budget sample, docs,
  active `nexigen-observe` artifacts). Stop and report dirty files if they
  overlap unexpectedly.

## 1. Metrics library, daemon config, and metricsd

- [x] 1.1 Delete `include/nexigen/metrics/detail/prometheus_render.hpp`,
  `src/metrics/prometheus_render.cpp`,
  `include/nexigen/metrics/detail/exposition_buffer.hpp`,
  `include/nexigen/metrics/detail/metric_http_server.hpp`,
  `include/nexigen/metrics/detail/http_front.hpp`, and the now-unused
  `include/nexigen/metrics/detail/metric_aggregator.hpp`; remove their entries
  from `src/metrics/CMakeLists.txt` and `src/metrics/com/CMakeLists.txt`
  (including the private `http_front.hpp` source/comment). Keep
  `core::http_parse` and its fuzz target for `nexigen-hub`.
- [x] 1.2 Update `MetricDaemonConfig` (`include/nexigen/metrics/metric_daemon_config.hpp`,
  `src/metrics/metric_daemon_config.cpp`): remove `bind_address`, `port`,
  `endpoint`, `enable_http`, `http_thread` from fields, validation, diagnostics,
  `to_json`/`from_json`, and the port-clamp helper. Keep non-throwing JSON
  parsing/best-effort unknown-key policy; update Doxygen/spec notes to the
  history-only config. Run `clang-format -i` on changed C++ files.
- [x] 1.3 Update `tools/nexigen-metricsd/main.cpp`: remove `HttpFront`,
  `ExpositionBuffer`, `MetricAggregator`, HTTP includes/uses, HTTP banner
  branch, exposition rendering, and aggregator updates from `drain_frames`;
  keep config loading/validation, Node, `Subscriber<MetricFrame>`, event
  listener, `WaitSet` drain, interval timer, `max_metrics` frame-window/
  subscriber capacity, `HistoryWriter` quota/flush/fsync, and clean signal
  shutdown. Verify startup banner names only subscription service and history
  path. Run `clang-format -i`.

## 2. Tests, scripts, fixtures, and quality metadata

- [x] 2.1 Delete `tests/metrics/prometheus_render_test.cpp`; remove its suite
  declaration/call from `tests/metrics/main.cpp` and source entry from
  `tests/CMakeLists.txt`.
- [x] 2.2 Trim `tests/metrics/daemon_components_test.cpp` to history
  append/rotation; remove aggregation, exposition/HTTP server/front tests,
  socket helpers and includes.
- [x] 2.3 Trim `tests/metrics/metrics_daemon_test.cpp` to the
  `MetricProvider -> Iceoryx2MetricSink -> subscriber -> HistoryWriter`
  end-to-end flow; remove aggregator and HTTP/exposition pieces and helpers.
- [x] 2.4 Update `tests/metrics/metric_daemon_config_test.cpp` for remaining
  fields and validation (service/storage/quota/flush/capacity/`bg_cpu_affinity`);
  assert `to_json` omits retired HTTP keys and `from_json` ignores them while
  keeping remaining fields. Update `tests/metrics/serialization_test.cpp` to
  stop checking `port == 9100`. Add `@scenario` bindings for
  `metrics/metrics-daemon#Daemon has no HTTP or Prometheus surface` and
  `metrics/metrics-daemon#Removed HTTP fields are absent` (or the matching
  renamed scenarios) and keep existing scenario bindings valid.
- [x] 2.5 Update `tools/nexigen-metricsd/cli_test.sh`,
  `tools/nexigen-metricsd/frames_test.sh`, and
  `tools/nexigen-metricsd/smoke_test.sh`: configurations contain no
  `bind_address`/`port`/`endpoint`/`enable_http`/`http_thread`; remove bind,
  endpoint, ephemeral-port and curl scrape checks; keep invalid service/storage,
  long service/event-name, history-path failure, frame ingestion, history
  creation, and SIGTERM clean-stop checks.
- [x] 2.6 Refresh `tests/quality/fixtures/configure-baseline-com.tsv` and
  `configure-baseline-nocom.tsv` for the removed metrics sources/headers and
  remove the stale `include/nexigen/metrics/detail/metric_http_server.hpp` row
  from `cmake/tidy-baseline.tsv` (and update the removed header's configure
  fixture entries, including `metric_aggregator.hpp`). Replace the deleted
  `src/metrics/prometheus_render.cpp` sample in
  `cmake/measure_build_budget.py` with `src/metrics/metric_daemon_config.cpp`
  (five paths remain calibrated); update current sample references in
  `docs/agents/quality-gates.md`. Keep `quality/build-budget.tsv`
  `public_headers` 575 and prepare `header_ratio` 1.366 with ADR 0099.

## 3. Specs, docs, ADR, and observer alignment

- [x] 3.1 Apply the spec deltas: `metrics/metrics-daemon` removes the four
  Prometheus/HTTP requirements and the two aggregation requirements, and
  updates history/config/diagnostics; `examples/suite-2-apps` removes
  Prometheus HTTP wording. Directly update
  `openspec/specs/metrics/metrics-daemon/spec.md` Purpose to history-only
  (delta Purpose is not merged for existing capabilities). Do not change other
  capability counts or add a new capability.
- [x] 3.2 Update active docs and diagrams listed in `design.md` D5 to remove
  Prometheus text, `GET /metrics`, `bind_address`/`port`/`endpoint`/
  `enable_http`/`http_thread`, `http_front.hpp`, and `prometheus_render`:
  metrics articles/deep dives/fragments, platform article, architecture tables
  and Mermaid diagrams, project brief/overview (and generated `.doc` if
  required), thread-management, low-latency guide, README, glossaries,
  CHANGELOG, and current quality-gates sample wording. Leave historical ADRs,
  archived changes, and explorations untouched.
- [x] 3.3 Add ADR 0100 (Accepted, 2026-12-24) recording Prometheus retirement,
  retained history-only `nexigen-metricsd`, removed `MetricDaemonConfig`
  fields, ignored retired JSON keys, rejected alternatives, `header_ratio`
  **1.363 -> 1.366** (`public_headers` 575 unchanged) and verification; update
  `quality/build-budget.tsv` `header_ratio` row with ADR 0100 and update
  `docs/adr/README.md` + `docs/agents/architecture-rules.md` refinement log.
  Update generated architecture facts
  (`python3 cmake/check_architecture_docs.py --root . --write` twice until
  clean) and `docs/project-overview-rus.doc` if tracked/generated.
- [x] 3.4 Verify the active `nexigen-observe` artifacts contain no `/metrics`
  route, Prometheus/OpenMetrics exporter requirement, or exporter task;
  observer keeps `/healthz`, JSON API/SSE, and embedded UI, and its workflow
  records `retire-prometheus-exposition` as prerequisite. Verify no active
  planning artifact reintroduces Prometheus exposition; coordinate future
  bounded-labels work without Prometheus escaping/naming constraints.

## 4. Verification and closeout

- [x] 4.1 Run static gates sequentially: `clang-format --dry-run --Werror` on
  changed C++/headers; `openspec validate retire-prometheus-exposition --strict`;
  `openspec validate --specs --strict`; `python3 cmake/check_build_budget.py
  --root .` and `--self-test`; `check_public_surface.py`;
  `check_architecture_docs.py` and `--self-test`;
  `gen_scenario_map.py --root . --check` and `--self-test`;
  `check_traceability.py --root .`; `check_ratchet.py --root .`;
  `check_docs_links.py --root .`; `check_architecture_docs.py --root .`;
  `check_layering.py`; `check_detail_privacy.py`; `check_link_graph.py`;
  `check_definitions_support.py`; `check_header_closure.py --root .`;
  `tests/quality/spec_consistency_test.py`; `scripts/run-quality-gates.sh`.
  Verify requirements 1 628, scenarios 4 754, headers 628 (575 public + 53
  detail), `source_cpp` 271, `header_ratio` 1.366 and no stale `/metrics`
  references outside historical/archived/exploration docs.
- [x] 4.2 Build and run sequentially with `-j 64` (never parallel heavy runs):
  targeted `nexigen_metrics_tests`/`nexigen_metrics_daemon_tests` and
  `nexigen_metricsd_{help,hostile_config,smoke,frames,cli}` tests in Debug and
  Release; configure-equivalence gate with refreshed COM/COM-free fixtures;
  both coverage tiers (`scripts/validate.sh --tier coverage` and
  `--tier coverage-com`); canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`. All cells pass with no new skips; keep
  coverage module floors and ratchet untouched. Targeted Debug/Release tests,
  configure-equivalence, and all eight matrix cells passed. Coverage tiers
  were run: `metrics` passed its floors, while both trees retained
  pre-existing unrelated module-floor debt (`chrono`, `exec`, `contracts`,
  `recorder` in COM-free; `app`, `contracts`, `recorder`, `exec`, `tools`,
  `phm`, `sm` and global in COM); no coverage floor was lowered.
- [x] 4.3 Closeout after review/archive: run `graphify update .`; archive the
  change; verify expected facts/amendment (requirements 1 628, scenarios 4 754,
  ADRs 98, archived changes 386, headers 628/575/53, source_cpp 271,
  header_ratio 1.366), `python3 cmake/check_architecture_docs.py --root .
  --check-change-facts <archive>`, final `openspec validate --specs --strict`
  and `--archived --strict`, `check_ratchet.py`, scenario map `--check`, and
  report clean/dirty status if no commit was requested. Verified with the
  current baseline facts: 210 capabilities, 1 684 requirements, 4 948
  scenarios, 99 ADRs, 388 archived changes, headers 628/575/53, `source_cpp`
  271, `header_ratio` 1.366; no commit was requested, so the working tree
  remains dirty with the change's files.

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
