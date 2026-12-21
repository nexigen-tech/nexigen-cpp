# Design

## Context

Baseline is clean `HEAD 2133cc11` (2026-12-21, after `enforce-archived-facts`):
19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 526 requirements, 4 356 scenarios, 70 ADRs,
354 archived changes; no active changes. All 23 archived changes with
`expected-facts.tsv` pass `--check-change-facts`, and the normal
architecture-docs gate now enforces them. `quality/scenario-map.tsv` has
**776 data rows / 776 unique annotations** at **776 / 4 356 = 17.81 %**
(global floor 17.72), residual **3 580**; `quality/ratchet.tsv` has
**63 gates**. All 4 356 scenario headings are unique; duplicate headings fail
`gen_scenario_map.py`.

Selected wave-4 capabilities (all currently 0 bound, total 266 additions):

| Capability | Total | Module | New module bound/total | Measured share | Floor |
|---|---:|---|---|---:|---:|
| `hw/can/viewer` | 96 | `hw` | 123 / 370 | 33.24 % (33.2432 %) | **33.24** |
| `logging/multi-producer` | 58 | `logging` | 120 / 397 | 30.23 % (30.2267 %) | **30.22** |
| `chrono/time-base` | 57 | `chrono` | 57 / 233 | 24.46 % (24.4635 %) | **24.46** |
| `exec/logging` | 55 | `exec` | 282 / 459 | 61.44 % (61.4379 %) | **61.43** |
| **Total** | **266** | `-` global | 1 042 / 4 356 | 23.92 % (23.9210 %) | **23.92** |

Residual unbound scenarios: 4 356 − 1 042 = **3 314**. Existing rows kept
byte-identical: `app` 40.82 (109/267), `com` 68.02 (134/197), `metrics` 23.68
(81/342), `core` 8.63 (24/278), `canopen` 8.10 (9/111), `synchro` 100.0
(98/98). A new `chrono` row grows the ratchet from 63 to **64 gates**; floors
are measured shares truncated down to two decimals, target 100.0 dated
2027-03-31.

## Goals / Non-Goals

**Goals:**

- Bind all 266 scenarios of `hw/can/viewer`, `logging/multi-producer`,
  `chrono/time-base` and `exec/logging` with exact truthful annotations beside
  deterministic assertions.
- Extend the scenario-map scanner to tool-local test directories
  (`tools/*/tests/`) so the existing `tools/nexigen-canview/tests/` suite can
  bind `hw/can/viewer` without moving tests or touching production tool code.
- Raise global/`hw`/`logging`/`exec` floors and add the `chrono` row;
  regenerate `quality/scenario-map.tsv` to 1 042 data rows; add ADR 0072 and
  sync active documentation (including stale 771/4351 prose).
- Preserve public API/behavior, existing tests/assertions/CTest names,
  coverage floors/exclusions, compile budgets, test-cycle budgets and all
  non-scenario ratchet rows.

**Non-Goals:**

- No bulk annotation of the remaining 3 314 scenarios; no comment-only or
  unverifying bindings; no production fault points or new APIs.
- No change to scenario-map schema, `test_id` derivation, duplicate-heading
  rules or annotation suffix set beyond adding `tools/*/tests/` scan roots.
- No production/header/`src/`/`tools` implementation/CMake edits, no new
  compiled target or test file (use existing canview/exec/logging/chrono
  suites; prefer existing files), no coverage/compile-surface/tidy/mutation
  work.

## Decisions

### D1. Truthful binding protocol and exact test mapping

For each capability read `openspec/specs/<capability>/spec.md` and map every
`Scenario:` heading to the existing assertion/test that verifies it. Place
`// @scenario <capability>#<exact heading>` (or `# @scenario` in a shell/Python
script) immediately above the checking assertion/test block. One canonical
annotation per `(capability, scenario)`; no duplicate annotations (gate rejects
duplicate headings and deduplicates pairs; keep one). If no assertion verifies
a scenario, add a focused deterministic assertion/test in the same existing
suite/binary (injected clocks/fakes/temp dirs/event waits; no fixed sleeps,
retries, quarantine, timeout inflation, production hooks). Preserve existing
test names/order/assertions; test CCN ≤15 hard (≤12 target). No production
changes; if a scenario is genuinely not observable without a production seam,
record the truthful bounded-evidence approach in ADR 0072 rather than adding a
false annotation.

Target source map (existing files; adjust only after inspecting exact tests):

- **`hw/can/viewer` (96)** — existing headless tool suite
  `tools/nexigen-canview/tests/`: `capture_test.cpp` (read-only channels,
  publisher presence, failures/restart/shutdown, loss classification,
  allocation guard), `views_test.cpp` (views/scopes/limits/clone/filter/find/
  rename/focus), `time_test.cpp` (time columns/delta/T0/UTC/anchor),
  `heatmap_test.cpp` (bit timing, bus load, bit activity, column cap),
  `model_test.cpp` (vocabulary/validation/budget/sequence), `session_test.cpp`
  (record/import/export/offline/replay), `config_test.cpp` (CLI/config/status),
  `cli_test.cpp` (identity/help/invalid args), `ring_test.cpp` (history ring/
  queues/eviction), `resources_test.cpp` (resource guard/storm/recovery/
  allocation failures), `pane_list_test.cpp`, `canopen_test.cpp`,
  `canopen_presentation_test.cpp`, and existing `*_test.sh` scripts
  (`acceptance_test.sh`, `exit_code_test.sh`, `graceful_shutdown_test.sh`).
  Add focused assertions in these existing files when a scenario has no
  verifier; no production canview changes.
- **`logging/multi-producer` (58)** — `tests/logging/producer_test.cpp`,
  `async_worker_test.cpp`, `worker_test.cpp`, `suppression_test.cpp`,
  `quiescence_test.cpp`, `stress_test.cpp`, `throughput_test.cpp`,
  `logger_core_test.cpp`, `log_record_test.cpp`, `spam_protection_test.cpp`,
  `logging_test_support.*`: shards/static storage, TLS registration, drop
  accounting, flush barriers/status, idle wake, summaries, slot reuse/adoption,
  live-pool registration, sink contract, meter counters, flush failure bounds.
- **`chrono/time-base` (57)** — `tests/chrono/time_base_test.cpp`,
  `chrono_test.cpp`, `branch_depth_test.cpp`, `provider_counters_test.cpp`:
  canonical scale/domain coefficients/seqlock publication, status/heartbeat,
  history, client attach/restart/epochs, holdover/fail-fast, daemon config,
  post-hoc resolution/UTC, serialization, any-to-any conversion, 1 Hz snapshot,
  RT execution, hardware access modes, diagnostics binding, host-counter
  certification, jitter-tolerant probes.
- **`exec/logging` (55)** — `tests/exec/execution_manager_logging_test.cpp`,
  `app_suite_test.cpp`, `em_orchestration_test.cpp`, `suite_control_test.cpp`,
  `suite_supervisor_control_test.cpp`, `cli_test.sh`, `state_client_test.cpp`,
  `instance_io_test.cpp`, `execution_time_budgets_test.cpp`,
  `execution_time_budgets_com_test.cpp`: diagnostics JSONL location/append,
  suite metadata/affinity, affinity failures, CLI command records, supervisor
  lifecycle/policy events, fork safety, best-effort logging, cold-path rule,
  state-write failures, level resolution/settings/anti-spam behavior.

No production edits: tests/scripts and generator only; tests are not product
coverage sources, so coverage denominator/floors stay unchanged.

### D2. Tool-local test scan in `gen_scenario_map.py`

`hw/can/viewer` assertions live in `tools/nexigen-canview/tests/`, not under
`tests/`. Extend `annotations(root)` to scan both `tests/**` and
`tools/*/tests/**` (only existing directories; same `SOURCE_SUFFIXES =
(".cpp", ".hpp", ".sh", ".py")`), recording the repo-relative path exactly as
before. Keep capability/scenario validation, duplicate-heading rejection,
one-canonical-pair behavior, `test_id`, TSV schema and ratchet semantics
unchanged. Extend `gen_scenario_map.py --self-test` with a synthetic
`tools/nexigen-demo/tests/demo_test.cpp` annotation proving the tool-local
source is accepted and recorded; keep all existing fixtures. Update the
scenario-binding wording in `docs/agents/quality-gates.md` to say annotations
are scanned under `tests/` and tool-local `tools/*/tests/` (C++/header `//`,
shell/Python `#`). Update `quality/traceability.tsv` `hw/can/viewer` and
`hw/can/viewer-session` rows to include `nexigen_canview_tests` where that
target actually executes those tests; verify `check_traceability.py`.

### D3. Ratchet rows and map regeneration

Update only `traceability.scenario` rows in `quality/ratchet.tsv` (keep all
other rows/format/dates/ADRs untouched; 63 → 64 gates):

```tsv
traceability.scenario	-	23.92	100.0	2027-03-31	0072-scenario-traceability-wave4.md
traceability.scenario	chrono	24.46	100.0	2027-03-31	0072-scenario-traceability-wave4.md
traceability.scenario	exec	61.43	100.0	2027-03-31	0072-scenario-traceability-wave4.md
traceability.scenario	hw	33.24	100.0	2027-03-31	0072-scenario-traceability-wave4.md
traceability.scenario	logging	30.22	100.0	2027-03-31	0072-scenario-traceability-wave4.md
```

Keep existing rows byte-identical: `app 40.82` (ADR 0066), `com 68.02` and
`metrics 23.68` (ADR 0069), `core 8.63`, `canopen 8.10`, `synchro 100.0 /
100.0 / -` (ADR 0064). Floors are measured shares truncated down to two
decimals; if final counts differ by a scenario, use the actual truncated floor
and record it in ADR 0072; never lower/remove a row.

Regenerate `quality/scenario-map.tsv` via `python3 cmake/gen_scenario_map.py
--root .`; verify **1 042 data rows / 1 042 unique annotations** (hw +96,
logging +58, chrono +57, exec +55), all headings recognized, source paths under
`tests/` or `tools/*/tests/`, 0 duplicate annotation pairs and 0 duplicate
scenario headings; existing 776 bindings preserved. `gen_scenario_map.py
--self-test` and `--check` green; no change to `cmake/gen_scenario_map.py`
other than the scan roots/self-test/docstring described in D2.

### D4. ADR 0072 and documentation sync

- Add `docs/adr/0072-scenario-traceability-wave4.md` (Accepted, 2026-12-21)
  with baseline 776/4356 = 17.81 %, capability/wave table (266 additions),
  annotation-to-test mapping/evidence (including tool-local canview tests),
  tool-local scan decision, five ratchet rows/64 gates, residual 3 314 unbound
  scenarios and next-wave candidates (`quality/definition-of-done` 55,
  `recorder/raw-storage` 54, `hub/http-api` 54, `tracing/tracer-provider` 53,
  `logview/presentation` 50, `app/command-line` 49, etc.), rejected
  alternatives (bulk/false annotation, moving canview tests or editing
  production tools, lowering rows, scanning non-test production sources) and
  verification evidence. No spec delta; keep `.openspec.yaml` `skip_specs: true`.
- Update `docs/agents/quality-gates.md` scenario-binding section (wave-4
  stats 1 042/4 356 = 23.92 %, floors/rows above, residual 3 314, tool-local
  `tools/*/tests/` scan and duplicate-heading gate retained);
  `docs/architecture.md` traceability row; `docs/project-brief.md`;
  `docs/project-overview.md`; `docs/project-overview-rus.md` (+ regenerate
  `docs/project-overview-rus.doc` with `python3 scripts/regenerate-rus-docs.py`);
  `quality/traceability.tsv` `quality/definition-of-done` note/tests;
  `CHANGELOG.md`. Sync the currently stale `771 / 4351 = 17.72 %` prose in
  active docs to the final wave-4 values (1 042 / 4 356 = 23.92 %, residual
  3 314).

### D5. Verification and archive

- `openspec validate scenario-traceability-wave4 --strict`; `python3
  cmake/gen_scenario_map.py --self-test` and `--root . --check`; `python3
  cmake/check_ratchet.py --root .` (64 gates); `check_traceability.py`;
  `check_architecture_docs.py --root .`; `check_docs_links.py`;
  `check_vocabulary.py`; `check_complexity.py --threshold 15`;
  `scripts/run-quality-gates.sh`; `report_test_cycle.py --self-test`.
- Affected test suites in COM and COM-free builds (`nexigen_logging_tests`,
  `nexigen_chrono_tests`, `nexigen_chrono_time_base_tests`,
  `nexigen_exec_*` logging/control/state suites) and `nexigen_canview_tests`
  in a canview/viewers build (`scripts/validate.sh --tier viewers --j 64` or
  configured `-DNEXIGEN_BUILD_CANVIEW=ON` tree); verify all existing
  assertions/names and new deterministic checks pass.
- Canonical coverage tiers sequentially with `-j 64` (`scripts/validate.sh
  --tier coverage`, `--tier coverage-com` with `NEXIGEN_ICEORYX2_SOURCE_DIR`
  as required) to confirm all floors/exclusions unchanged and green; full
  sequential eight-cell `scripts/run-test-matrix.sh -j 64`: all eight PASS,
  zero failures, only existing named skips; run `report_test_cycle.py --root .`
  report-only and record timings in ADR 0072/CHANGELOG (do not tighten/fail
  budgets in this change). No generated logs committed.
- Archive and refresh facts: `graphify update .`, archive,
  `python3 cmake/check_architecture_docs.py --root . --write` twice clean,
  verify facts: modules 19, headers 620 (567+53), `source_cpp` 249, CLI tools
  20, capabilities 198, requirements 1 526, scenarios 4 356 unchanged; ADRs
  **70 → 71**, archived changes **354 → 355**. The normal gate now enforces
  archived facts: run `--check-change-facts` on the archived change and on all
  23 predecessor archives with `expected-facts.tsv`; add append-only
  `amendment.md` entries (`adrs: 71`, `archived_changes: 355` and any other
  moved actual value) with exact references in the same commit; verify
  `scripts/run-quality-gates.sh` green and `openspec list` empty / `git status`
  clean after commit.
