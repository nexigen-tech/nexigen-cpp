# Design

## Context

See `proposal.md` — Why. Baseline on the current working tree
(`python3 cmake/check_architecture_docs.py --root . --show-facts`): 19 modules,
548 headers (494 public + 54 detail), 283 `src/` `.cpp`, 23 CLI tools, 250
capabilities, 1 942 requirements, 5 956 scenarios, 131 ADRs, 423 archived
changes. `quality/build-budget.tsv` records `public_headers 494`,
`header_ratio 0.946360153256705` (494 headers / 522 `src`+`tools` `.cpp`),
`json_reach_share 1.4` (7 / 494), `json_direct_carriers 6`,
`header_closure_over_50 0`; `cmake/header-closure-budget.tsv` has 42 rows;
`quality/header-cost.tsv` and `cmake/header-cost-sample.txt` have 49 rows;
`quality/ratchet.tsv` has 70 rows including `coverage.module hub 97.5` and
`traceability.scenario hub 40.0`; `quality/traceability-risk.tsv` has 250 rows
including four `hub/*` capabilities; `cmake/tidy-baseline.tsv` is 79 rows /
244 findings including two `tests/hub` rows.

The tree currently contains:

- module `hub`: 13 public headers under `include/nexigen/hub/`, `src/hub/`
  with `CMakeLists.txt`, nine `.cpp` units and private router/SSE/transport
  headers; `nexigen_hub` STATIC target, `nexigen::hub` alias, export/install
  rules in `CMakeLists.txt` and `src/hub/CMakeLists.txt`;
- executable `nexigen-hub` in `tools/nexigen-hub/main.cpp`, linked to
  `nexigen_hub`, plus `tests/hub/**` (10 files) and CTests
  `nexigen_hub_tests`, `nexigen_hub_cli_tests`, `nexigen_hub_help`;
- packaging checks `tests/packaging/consumer/hub_json.cpp`,
  `nexigen_hub_json_consumer`, hub entries in `tests/packaging/smoke_test.sh`
  and `packaging_contract_test.py`;
- orphan `core` parser `include/nexigen/core/http_parse.hpp`, its
  `nexigen_core` FILE_SET entry, `tests/fuzz/http_parse_fuzz.cpp`, its four-file
  corpus, `nexigen_http_parse_fuzz` in `cmake/Fuzzers.cmake`,
  `scripts/run-fuzz-matrix.sh`, `.github/workflows/ci.yml`,
  `cmake/check_fuzz_status.py` and `tests/fuzz/README.md`;
- four OpenSpec capabilities `hub/{discovery,http-api,streaming,web-ui}`
  (44 requirements / 135 scenarios) and active docs/tests/registries naming
  them.

`nexigen-observe` is tool-local under `tools/nexigen-observe/`, COM + Linux
only, and is not installed. It already provides the host L1/L2 view, EM/PHM/SM/
Recorder/metrics/time-base read channels, bounded live series, own logs,
history/offline/session views, HTTP/JSON/SSE with auth/TLS and an embedded Web
UI. It has no raw `stdout.log`/`stderr.log`/`app.jsonl` tailer, one
`run_dir`/`session` rather than repeatable `--run-dir`, and no COM-free build.

## Goals / Non-Goals

**Goals:**

- Delete `hub` completely from source, install/export surface, packaging, tests,
  specs, active docs and quality registries with no shim or alias.
- Delete the orphan `core/http_parse.hpp` and HTTP parser fuzz target/corpus,
  moving the documented fuzz contract from six to five targets.
- Keep `nexigen-observe` unchanged as the sole observability console and keep
  all retained modules/tools/hot paths behavior- and ABI-identical.
- Lower the measured public-header/ratio ceilings and record the unavoidable
  ADR-backed `json_reach_share` increase 1.4 → 1.5 % caused by shrinking the
  denominator; do not lower any coverage/traceability floor.
- Add capability `quality/retire-nexigen-hub` (5 requirements / 20 scenarios),
  ADR 0133, fail-closed ADR-backed ratchet-row retirement, refreshed evidence
  and single-pass closeout.

**Non-Goals:**

- Do not install `nexigen-observe` into `<prefix>/bin` or add `NEXIGEN_BUILD_OBSERVE`
  packaging support in this change (observe remains a build-tree tool); this
  keeps packaging scope focused on removing hub.
- Do not add raw file-stream replay, multi-root `--run-dir`, COM-free
  operation, or a replacement `/api/tree`/`/api/streams` endpoint to observe;
  if product needs them, design them as a separate observe change.
- Do not modify historical ADRs, archived changes, `docs/platform-ideas/`
  explorations, `docs/code-analysis-2026-11-03.md`, `docs/project-analysis.md`
  bodies, or `quality/archive-fact-corrections.tsv` historical rows.
- Do not change any retained runtime behavior, schema, contract, config,
  diagnostics, host metric/fact registration or application hot path.

## Decisions

### D1. Remove the whole `hub` module, tool, package surface and tests

Delete `include/nexigen/hub/**`, `src/hub/**`, `tools/nexigen-hub/`,
`tests/hub/**`, `tests/packaging/consumer/hub_json.cpp`, the four
`openspec/specs/hub/*` specs, `docs/nexigen-hub.md` and
`docs/articles/hub.md`. Remove `add_subdirectory(src/hub)` from root CMake,
`nexigen-hub` from `tools/CMakeLists.txt` (target, help test, install rule),
`nexigen_hub`/`nexigen::hub` from `NEXIGEN_EXPORT_TARGETS` and target
properties, `nexigen_hub` from `cmake/link-targets.tsv`, `hub` from
`cmake/layering.tsv`, `hub` coverage scopes/dependencies/regex from
`cmake/Coverage.cmake` and `cmake/coverage_report.py`, hub test/PCH entries
from `tests/CMakeLists.txt`, and hub entries from packaging smoke tests and the
packaging consumer CMake.

The installed package therefore drops from 19 to 18 scored modules and exports
no `nexigen::hub`. Breakage is intentional (pre-release package, ADR 0133); no
forwarding header or alias target is created. Alternative kept module stub or
`tools/hub` shim rejected because it preserves dead compile/install surface
without a consumer.

### D2. Retire `core/http_parse.hpp` and the HTTP parser fuzz target

`include/nexigen/core/http_parse.hpp` was moved from `hub/detail` in ADR 0021
and after hub removal only `tests/fuzz/http_parse_fuzz.cpp` consumes it. Delete
the header, its `src/core/CMakeLists.txt` FILE_SET row, the fuzz harness/corpus
and all references in `cmake/Fuzzers.cmake`, `scripts/run-fuzz-matrix.sh`,
`.github/workflows/ci.yml`, `cmake/check_fuzz_status.py`,
`tests/fuzz/README.md`, README and active quality docs; update the
`quality/definition-of-done` fuzz requirement and scenarios from six to five
targets (`eds_sdo`, `nxrec_reader`, `mcap_chunk`, `settings_json`,
`schema_descriptor`). Keeping a public parser header with comments tied to the
deleted `hub/http-api` spec would preserve dead public surface; a replacement
generic HTTP fuzz target is unnecessary because no production HTTP server
remains in the library (observe owns its own tool-local parser). All remaining
fuzz targets keep their corpora, CI jobs and 30-day rule.

### D3. Packaging probes switch to retained tools; observe installation deferred

With hub gone, the only always-built installed tool is `nexigen-export`; in
COM builds `nexigen-exec` is also installed. Update `tests/packaging/smoke_test.sh`
to require `nexigen-export` under tools ON, require `nexigen-exec` only for
COM, assert no `nexigen-hub` binary and no hub headers/archive/export target,
and remove the hub JSON consumer from `tests/packaging/consumer/CMakeLists.txt`
and `smoke_test.sh`. `packaging_contract_test.py` keeps its COM-free tools-ON
probe by checking `nexigen-export` in the generated install rules and absence
of `nexigen-hub`/`nexigen_hub`; its explanatory output and scenario annotation
are updated. Installing `nexigen-observe` is explicitly deferred: it is
COM/Linux-only and optional (`NEXIGEN_BUILD_OBSERVE`), so adding its install
rule would expand packaging/compatibility beyond this retirement. `packaging`
spec is updated in the same change.

### D4. Accepted observability behavior change

`nexigen-observe` becomes the sole observability console. The following
hub-only behavior is intentionally retired (documented in ADR 0133 and
`docs/observe.md`): COM-free HTTP/SSE/web UI, inotify discovery over repeatable
`--run-dir` roots, and raw file-stream replay of `stdout.log`, `stderr.log`,
`app.jsonl`, `metrics.jsonl`, `traces.jsonl`, `chrono.jsonl` and
`execution_manager.jsonl` per attempt. Observe already reads durable
`execution_manager.jsonl`, `chrono.jsonl`, `sm-audit.log`, `phmd-faults.log`,
`metricsd`/`logd`/`traced` artifacts and sessions, and live COM channels.
No new COM-free fallback or replacement HTTP route is added in this change.

### D5. Budget, sample and registry arithmetic

Exact projected post-change numbers:

| Item | Before | After | Rule |
|---|---:|---:|---|
| modules | 19 | 18 | remove `hub` row |
| headers total/public/detail | 548/494/54 | 534/480/54 | remove 13 hub + 1 `core/http_parse.hpp` public headers |
| `source_cpp` | 283 | 274 | remove 9 `src/hub/*.cpp` |
| CLI tools | 23 | 22 | remove `tools/nexigen-hub` |
| `public_headers` | 494 | 480 | lower ceiling in same change |
| `header_ratio` | 0.946360153256705 (494/522) | 0.9375 (480/512) | 9 src + 1 tool `.cpp` removed; lower ceiling |
| `json_reach_share` | 1.4 % (7/494) | 1.5 % (7/480) | denominator shrinks; ADR 0133 must name `json_reach_share` and `1.5`; target stays equal to value |
| `json_direct_carriers` | 6 | 6 | no direct JSON header removed |
| `header_closure_over_50` | 0 | 0 | unchanged |
| JSON-free list | 219 | 209 | remove 10 hub list entries (`http_parse` was not listed) |
| header-cost sample/artifact | 49 | 48 | remove `hub/hub_tree.hpp` row; keep protocol v1, runs=5, hard bound 5 000 ms unchanged |
| tidy baseline | 79 rows/244 | 77 rows/241 | remove two `tests/hub` rows |
| coverage/traceability ratchet rows | 70 | 68 | remove `coverage.module hub` and `traceability.scenario hub` |
| risk/traceability rows | 250 | 247 | −4 hub +1 `quality/retire-nexigen-hub` (critical 103, standard 94, low 50) |
| header-closure budget | 42 | 42 | no hub rows exist |
| definitions-support / headers-size / test-size | 12 / 0 / 0 | same | no hub rows |
| facts | 19/548/494/54/283/23/250/1942/5956/131/423 | 18/534/480/54/274/22/247/1903/5840/132/424 | +5 req/20 scen new cap, −44 req/135 scen hub specs, −1 coverage scenario |

`cmake/measure_build_budget.py` replaces `src/hub/discovery.cpp` with
`src/exec/instance/instance_lifecycle.cpp` in its five-path sample (existing
calibration check requires exactly five; report-only `incremental_p95_ms` may
be refreshed by measurement but never gates). `cmake/header-cost-sample.txt`
removes the hub representative row rather than adding a replacement so the
sample remains one representative per existing module plus recorded heavy
headers; `quality/header-cost.tsv` removes the corresponding row (48 rows).
`quality/build-budget.tsv` rows cite `0133-retire-nexigen-hub.md` for
`public_headers`/`header_ratio`/`json_reach_share` (ADR names all three metrics
and values; increase check only applies to `json_reach_share`).

### D6. ADR-backed ratchet row retirement in `check_ratchet.py`

`check_ratchet.py` currently rejects every missing gate/scope row relative to
`HEAD` even when its module/capability disappears. Add a fail-closed removal
rule: a missing row is accepted only when an **Accepted** ADR under
`docs/adr/` (threshold `- **Status:** Accepted` or equivalent accepted status
line) contains the exact literal pair `<gate> <scope>` (for this change
`coverage.module hub` and `traceability.scenario hub`). The ADR 0133 text will
name both exact pairs. Any missing row without such an ADR, or with a
proposed/superseded ADR or partial token match, still fails with the existing
`ratchet: <gate> <scope> was removed` diagnostic. Add self-test fixtures for
accepted-with-ADR, no-ADR and non-accepted-ADR cases; update the `check_ratchet`
docstring and `docs/agents/quality-gates.md`. Risk-row removal needs no new
rule: `quality/traceability-risk.tsv` rows for removed capabilities are
accepted once their specs are gone (`compare_risk` already checks spec
existence), while new capability row is `quality/retire-nexigen-hub` standard
100.0.

`quality/traceability.tsv` removes four `hub/*` rows and adds the new
capability row; `quality/scenario-map.tsv` is regenerated from specs and
`@scenario` annotations (4079 −54 hub/http-api bindings +20 new = 4045 rows);
`quality/ratchet.tsv` removes the two hub rows and `gen_scenario_map.py
--update-floors` raises stale global/tier floors to new measured shares (never
lowers). Expected new scenario total is 5 840 (hub 135 + coverage hub scenario
1 removed, new capability 20 added) and map total 4 045, giving ~69.25 %
global binding; script computes exact truncated values.

### D7. New capability, ADR and test layout

Add `openspec/changes/retire-nexigen-hub/specs/quality/retire-nexigen-hub/spec.md`
with 5 requirements / 20 scenarios covering: (1) complete module/tool/package/
test removal and 18-module/534-header/480-public facts; (2) `http_parse` and
fuzz retirement with five remaining targets; (3) build-budget and ADR-backed
ratchet/scenario/risk/sample evidence; (4) active contracts/docs/TODO/glossary
and frozen history; (5) capability test/ADR/facts/final sequential verification/
closeout. Implement `tests/quality/retire_nexigen_hub_test.py` (≤500 lines,
exactly 20 `@scenario quality/retire-nexigen-hub#...` annotations, stdlib only,
compiler-free where possible, temp fixtures for packaging/ratchet negatives)
and register `nexigen_retire_nexigen_hub_test` in both Python CTest branches
(quality label, timeout 120, `SKIP_RETURN_CODE 77`). Add ADR
`docs/adr/0133-retire-nexigen-hub.md` (Accepted, 2026-12-29) with rationale,
deleted surface, accepted lost behavior, exact budget/fuzz/ratchet values,
alternatives (keep module, keep tool wrapper, keep `http_parse`, install
observe now, retain COM-free console) and verification evidence; add its row
to `docs/adr/README.md` and refinement log in `docs/agents/architecture-rules.md`.

### D8. Mechanical refresh of active tests/docs; freeze history

Many active tests/fixtures hardcode current facts and sample paths. Update them
mechanically to the new authoritative values without weakening assertions:
public-surface compression/retirement/exception/wide-header tests;
`config_api_gate_test.py`, `json_contract_generated_gate_test.py`,
`json_schema_compiled_data_{test,ownership_test}.py`,
`json_schema_runtime_test.py`, `quick_architecture_hygiene_test.py`,
`test_suite_retirement_test.py`, `quality_gates_docs_gate_test.py`,
`archive_fact_corrections_test.py`, `critical_scenario_traceability_test.py`,
`spec_consistency_test.py`, `measurement_calibration_test.py`,
`tests/contracts/payload_golden_test.cpp` (remove hub consumer/header entry),
`tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` (remove hub
target/sources/headers), `cmake/tidy-baseline.tsv`, `cmake/shim-budget.tsv`
(remove hub row), `cmake/header-cost-sample.txt`/`quality/header-cost.tsv`.
Active docs update: `README.md`, `AGENTS.md`, `TODO.md` (remove hub dashboard
item, keep historical notes/residual section), `docs/architecture.md` (module
tables, Mermaid process/telemetry/observation diagrams, module tool table,
link to observe), `docs/project-brief.md`, `docs/project-overview.md`,
`docs/project-overview-rus.md` (and generated `project-overview-rus.doc` if
required), `GLOSSARY.md`/`GLOSSARY_RUS.md` (remove hub/module-specific terms,
keep time-base hub scale terms), `docs/observe.md` (remove `nexigen_hub`
dependency phrasing; note retired behavior/sole console), `docs/agents/*`,
`docs/articles/{platform,logging}.md`, `mkdocs.yml` nav, plus generated
architecture facts (`check_architecture_docs.py --write`) and quality summary
(`check_quality_gates_docs.py --write`). Historical paths
`docs/adr/**`, `openspec/changes/archive/**`, `docs/platform-ideas/**`,
`docs/code-analysis-2026-11-03.md`, `docs/project-analysis.md` and historical
CHANGELOG/archive-fact ledger rows stay untouched except ADR 0133 and new
CHANGELOG entry. `docs/specs` symlink needs no separate edit.

### D9. No runtime concurrency/layout change

No new production code is added; therefore no new `alignas(64)`,
shard sizing, atomic protocol or `std::memory_order` choice is introduced.
Deleted hub code was cold-path single-threaded/epoll code; deletion reduces
binary/library footprint, build time and test wall time. Remaining hot paths
(producer rings, logger core, metrics/tracing, COM, exec, app) keep their exact
layout, atomics, ordering and allocation behavior. `nexigen-observe` remains
build-tree-only and unchanged.

## Risks / Trade-offs

- **[Hidden hub references / hardcoded facts]** → Task greps production,
  build, specs, active docs and tests for `hub`, `nexigen_hub`, `http_parse`,
  `494`, `548`, `19 modules`, `23 CLI`, `5956`; update active files while
  allowlisting historical paths; add new 20-scenario test for absence and
  regression cases; run all static/quality gates.
- **[Package/API breakage for `nexigen::hub` consumers]** → Intentional
  breaking removal without shim (pre-release package); ADR 0133 records it and
  packaging/consumer/install smoke tests prove the retained export/install
  surface works in COM and COM-free modes.
- **[Coverage aggregate changes when hub files disappear]** → Hub was at its
  97.5 % floor; run both coverage tiers sequentially, remove the hub coverage
  row and scopes, and if aggregate dips below a floor, triage and add tests or
  an explicit ADR rather than silently lowering any floor.
- **[Ratchet removal loop-hole]** → Only exact `<gate> <scope>` literal in an
  Accepted ADR permits removal; negative self-test fixtures prove missing,
  malformed or non-accepted ADR still fails; all other rows remain shrink-only.
- **[`json_reach_share` rises 1.4→1.5 % without new parser carriers]** →
  ADR 0133 explicitly records metric, old/new value and explanation (7
  reachable headers over smaller denominator); `json_direct_carriers` and
  `header_closure_over_50` remain unchanged; `check_build_budget` baseline
  governance verifies the ADR mention.
- **[Lost hub-only features]** → Documented accepted behavior change in
  ADR 0133/docs/proposal: COM-free console, multi-root file discovery and raw
  stdout/stderr/JSONL replay are not replicated by observe; any future need
  is a separate observe feature change, not a hidden compatibility goal.
- **[Documentation/generated-fact drift]** → Run `check_architecture_docs.py
  --write` and `check_quality_gates_docs.py --write` after all deletions, then
  validate facts/specs/docs links and check historical files via git diff
  (only new ADR/CHANGELOG/ledger entries may touch historical records).

## Migration Plan

1. Start from a committed baseline (commit the pending `TODO.md`/`CHANGELOG.md`
   roadmap refresh separately first if the worktree is dirty).
2. Delete hub module/tool/tests/packaging probes, `core/http_parse` and fuzz
   target/corpus; remove CMake/build/coverage/layering/link/registry entries.
3. Update specs/deltas, add `quality/retire-nexigen-hub` spec + test + CTest,
   add ADR 0133 and `check_ratchet.py` ADR-backed removal rule with self-tests.
4. Refresh budgets/ratchets/risk/traceability/scenario-map/header-cost/tidy/
   configure fixtures and generated summaries; mechanical active test/doc
   refresh with historical files frozen.
5. Run static gates, targeted tests (packaging/quality/fuzz/coverage-ratchet),
   `--tier ci`, both coverage tiers, canonical eight-cell matrix sequentially
   `-j 64`; fix failures without lowering thresholds; run `graphify update .`;
   archive with one-pass ledger closeout for `retire-nexigen-hub` on
   2026-12-29 and verify expected facts.
6. Rollback is `git revert` of the change commit; no migration/data conversion
   exists because no runtime data format changes.

## Open Questions

None: scope is fixed as full module/tool retirement plus orphan parser/fuzz
removal, observe installation and new observe raw-stream/multi-root features
are explicitly deferred to separate changes.
