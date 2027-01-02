# Quality gates

The repository has a set of fast static gates and one measured coverage gate. All
of them already run in CI; this page describes the local wiring so a commit
cannot carry a violation that CI later rejects.

## Install

```sh
scripts/install-git-hooks.sh
```

The installer point `core.hooksPath` at `.githooks/` (no files are copied to
`.git/hooks`), marks the hook scripts executable, and reports any missing tool.
It is idempotent.

## What runs where

| Gate | Script | Scope |
|---|---|---|
| Complexity (CCN ≤ 15) | `cmake/check_complexity.py` | `include/ src/ tests/ tools/ benchmarks/` |
| Naming (PascalCase types) | `cmake/check_naming.py` | tracked C++ sources |
| Result value (`.value()`) | `cmake/check_result_value.py` | tracked C++ sources |
| RTTI policy (production sources + compile mode) | `cmake/check_rtti_policy.py` | production C++ sources under `include/ src/ tools/ examples/ benchmarks/`; project compile commands via `compile_commands.json` |
| JSON field vocabulary | `cmake/check_json_field_vocabulary.py` | `--root .` |
| Safety traceability | `cmake/check_safety_traceability.py` | mandate table |
| Quality ratchet | `cmake/check_ratchet.py` | `quality/ratchet.tsv` |
| Flake policy | `cmake/check_flake_policy.py` | retries, `cmake/quarantine.tsv`, `quality/flake-report.tsv` |
| Capability binding | `cmake/check_traceability.py` | `quality/traceability.tsv` |
| Spec consistency | `tests/quality/spec_consistency_test.py` | `openspec/specs/quality/definition-of-done`, `app/compile-surface`, `quality/public-surface` vs `cmake/release_bar.py::gates()`, `cmake/header-closure-budget.tsv`, `quality/build-budget.tsv` |
| Scenario binding | `cmake/gen_scenario_map.py --check` | `// @scenario` annotations, `quality/scenario-map.tsv` |
| Vocabulary | `cmake/check_vocabulary.py` | `GLOSSARY.md` aliases, `cmake/vocabulary-allowlist.tsv` |
| Build budget | `cmake/check_build_budget.py` | `quality/build-budget.tsv` (five-column baseline/ADR governance, ADR 0049), `quality/foundational-headers.txt` |
| Definitions-support registry | `cmake/check_definitions_support.py` | `cmake/definitions-support.tsv` (strict five-column registry, ADR 0051), `include/nexigen/`, `docs/adr/` |
| Sampled header cost (release bar) | `cmake/measure_header_cost.py`, `cmake/release_bar.py` (`header-cost`) | `cmake/header-cost-sample.txt`, `quality/header-cost.tsv`, `quality/release-bar.tsv` |
| Latency budget + regression | `cmake/check_latency.py --budget`, `cmake/release_bar.py` (`latency`) | `quality/latency.tsv`, `quality/latency-budget.tsv`, `quality/latency-history.tsv` (nightly artifacts) |
| Module layering | `cmake/check_layering.py` | `cmake/layering.tsv`, `cmake/layering-baseline.tsv`, `quality/shim-budget.tsv` |
| Layering review rules | `cmake/check_layering_review_rules.py` | `include/nexigen/`, `src/`, `tools/nexigen-*` |
| Test scheduling (`RUN_SERIAL` allowlist) | `cmake/check_test_scheduling.py` | `quality/run-serial-allowlist.tsv`, `cmake/TestScheduling.cmake`, test/tool/example CMake files |
| Architecture/documentation facts parity | `cmake/check_architecture_docs.py` | `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview-rus.md`, `docs/project-overview.md`, `README.md`, `cmake/layering.tsv`, `cmake/link-targets.tsv`, `include/nexigen/`, CMake targets, `openspec/specs/`, `openspec/config.yaml` platform/module map, `docs/adr/` |
| Docs drift (links, paths, legacy tokens) | `cmake/check_docs_links.py` | active docs (`README.md`, `TODO.md`, `GLOSSARY*.md`, `docs/*.md`, `docs/agents/*.md`, `docs/articles/**/*.md`, `docs/safety/**/*.md`), normative specs (`openspec/specs/**/*.md`; local links + legacy tokens, no path resolution), `cmake/docs-drift-allowlist.txt` |
| Detail privacy | `cmake/check_detail_privacy.py` | `cmake/detail-api-baseline.tsv` |
| Link graph | `cmake/check_link_graph.py` | `cmake/link-targets.tsv`, `cmake/layering.tsv`, `cmake/link-graph-baseline.tsv` |
| JSON-free headers | `cmake/check_json_free.py` | `cmake/json-free-headers.txt` |
| COM transport-free encapsulation / vocabulary | `cmake/check_com_dependencies.py` | every installed header under `include/nexigen/`, `cmake/com-groups.tsv`, `cmake/com-vocabulary-baseline.tsv` |
| Header closure budget | `cmake/check_header_closure.py` | `cmake/header-closure-budget.tsv` |
| Header size budget | `cmake/check_header_size.py` | `include/nexigen/`, `cmake/header-size-budget.tsv`, `cmake/header-closure-budget.tsv` |
| Test source size budget | `cmake/check_test_size.py` | `tests/`, `tools/*/tests/`, `cmake/test-size-budget.tsv` |
| Header prints | `cmake/check_header_prints.py` | `include/nexigen/` |
| Module namespace | `cmake/check_module_namespace.py` | `include/nexigen/<module>/`, `cmake/module-namespace-exceptions.tsv` |
| Viewer duplication | `cmake/check_viewer_duplication.py` | `tools/nexigen-*/` vs `tools/viewer-common/`, `cmake/viewer-duplication-exceptions.tsv` |
| Public surface | `cmake/check_public_surface.py` | `cmake/public-surface.tsv` |
| Privileged tools | `cmake/check_privileged_tools.py` | `cmake/privileged-tools.tsv`, `tools/*` production sources, `docs/adr/`, tool CMake and tests (ADR 0102) |
| Platform contracts | `cmake/check_contract_compatibility.py` | `quality/platform-contracts.tsv`, registered source markers, `docs/adr/`, baseline version/ADR policy (ADR 0104) |
| Host metric catalog | `cmake/check_host_metrics_catalog.py` | `quality/host-metrics.tsv`, emitted bridge/probe descriptors, `quality/platform-contracts.tsv` row, baseline catalog version (ADR 0105) |
| Host facts | `cmake/check_host_facts.py` | `quality/host-facts.tsv`, `kHostSources`, bridge/observe adapters, shared read-only sources, `quality/platform-contracts.tsv` row, baseline `facts_version` (ADR 0106) |
| JSON schema contracts | `cmake/check_json_schema_compatibility.py` | `quality/json-schemas.tsv`, `schemas/**/*.schema.json`, golden examples, `quality/platform-contracts.tsv` row, baseline structural compatibility (ADR 0107/0109) |
| JSON contract descriptors | `cmake/check_json_contract_generated.py` | generated C++ descriptors/manifest, catalog coverage, parity counts and descriptor drift (ADR 0109) |
| JSON schema enforcement | `cmake/check_json_schema_enforcement.py` | profile registry + `json-schema-profiles` platform-contract sync/baseline, consumed generated validation results, structured diagnostics, generated normalizers and `parser-partial` coverage (ADR 0111/0123) |
| JSON schema runtime | `cmake/check_json_contract_generated.py`, `cmake/check_json_schema_enforcement.py` | shared private core runtime (`json_field.hpp`/`src/core/json_field.cpp`), declaration-only owner headers + paired compiled `src/<owner>/generated/json_schema_validation.cpp` units (headers ≤800 lines, units ≤8 000 lines, manifest `production_descriptors 3` with `source`, `engine_copies=0`), profile contract version/ADR/baseline (ADR 0123/0126) |
| Config API | `cmake/check_config_api.py` | `quality/config-api.tsv` v3 with validated-config/validated-policy/validated-loader/builder-setter/builder-build rows, qualified nested builder extraction, immutability/storage/factory checks, old-member-row and raw/shims rejection, data-driven `MODULE_RULES` and ADR 0112–0121 |
| Quality-gates numeric summary | `cmake/check_quality_gates_docs.py` | `docs/agents/quality-gates.md` summary region vs `quality/ratchet.tsv`, `quality/traceability-risk.tsv`, `quality/scenario-map.tsv`, `openspec/specs/**/spec.md`, `cmake/header-closure-budget.tsv`, `cmake/test-size-budget.tsv` (ADR 0125) |
| Coverage floors | `cmake --build <dir> --target coverage` | per-module line coverage |

`benchmarks/` is part of the complexity contract: the storage benchmark is a
measurement tool, not an exemption. The three runner paths and the MCAP scan
path are decomposed onto `benchmarks/recorder/run_common.hpp` and stay within
the CCN budget.

## Scenario binding ratchet

`python3 cmake/gen_scenario_map.py --root . --check` scans exact
`@scenario <capability>#<Scenario: heading>` annotations under `tests/`,
tool-local `tools/*/tests/`, and CMake-indexed tool-local test sources outside
those roots (C++/C++ header `//`, shell/Python `#` comments), validates
capability and scenario names against
`openspec/specs/**/spec.md`, and validates `quality/traceability-risk.tsv`: one
row per capability (`# capability<TAB>tier<TAB>floor<TAB>reason`, with row and
tier counts in the generated [Numeric quality summary](#numeric-quality-summary)
region, optional fifth column `adr`)
with tier `critical`, `standard` or `low`, a shrink-only
percentage floor in `[0, 100]` and a non-empty reason. Missing, duplicate,
stale, malformed, unknown-tier or malformed-ADR risk rows fail with
deterministic diagnostics naming the row/line, capability and invalid
tier/floor. Every `critical` risk row must record floor `100.0` (a lower floor
fails immediately with `critical floor must be 100.00%, got <floor>%`), and a
critical capability with any unbound scenario fails immediately naming the
capability, measured share and unbound count, independent of the
`2027-12-31` target date (the dated target diagnostic is retained). A new
critical capability therefore passes only when fully bound at floor `100.0`;
standard/low partial floors remain valid only below 100 % target; a
genuinely closed standard tier (every standard capability fully bound at floor
`100.0`, measured share `100.00 %`) may record target `100.0`, while an
incomplete standard tier and `tier:low` still reject target `100.0`. Floors are
the truncated measured archive share
`(bound * 10000 // total) / 100.0`; a capability below its registered floor
fails naming the capability, measured share and floor, and a recorded floor
below the truncated measured share fails `--check` naming the capability,
recorded floor, truncated measured share and `bound/total`. `--today
YYYY-MM-DD` overrides the target-date clock for deterministic checks.

`cmake/check_ratchet.py` parses `quality/traceability-risk.tsv` strictly and
compares its floors and rows with the baseline at `HEAD` (or an explicit
`--risk-baseline` fixture file): a lowered capability floor fails naming the
capability, baseline floor and new floor; a removed row fails naming the
capability while its `openspec/specs/<capability>/spec.md` still exists; a
raised floor is accepted and a tier change alone is not a floor error. A
deliberate standard/low decrease passes only when the optional fifth-column
`adr` names an accepted record under `docs/adr/` mentioning both
`traceability.risk` and the capability path; a `critical` floor can never be
lowered, not even with an ADR (ADR 0128). A removed `quality/ratchet.tsv` row
is accepted only when an Accepted ADR under `docs/adr/` contains the exact
literal `<gate> <scope>` pair (for example `coverage.module hub` and
`traceability.scenario hub`, ADR 0133); a missing, proposed/superseded or
partial-token ADR still fails with the existing
`ratchet: <gate> <scope> was removed` diagnostic (self-tested fixtures cover
the exact-ADR, missing-ADR and non-accepted/partial-ADR cases). On success the
gate reports both gate and risk-floor counts
(`ratchet: <N> gates accepted; <M> risk floors accepted`).

The gate compares the regenerated five-column rows with the committed
`quality/scenario-map.tsv` **read-only** (stale or missing output fails naming
the changed row count; the gate never writes in `--check`), reports global,
module, tier and per-capability shares, and enforces every
`traceability.scenario` row in `quality/ratchet.tsv`. Scopes are the required
global `-`, known modules, and the tier scopes `tier:critical`,
`tier:standard` and `tier:low`. General rules apply to every scope:
`target >= floor`; `target > floor` requires an ISO `YYYY-MM-DD` target date;
once that date is reached, measured share below target fails naming scope,
measured share, target and date. `tier:critical` must set floor `100.0` and
target `100.0` dated `2027-12-31`; `tier:standard` may target `100.0` only
when the closed-standard predicate holds (every standard capability
`bound == total` and risk floor `100.0`, measured `100.00 %`, floor `100.0`),
while an incomplete standard tier and `tier:low` must target below 100 %; any
critical capability with an unbound scenario fails immediately
naming the capability, bound share and unbound count, independent of the
target date (the dated diagnostic is retained). The global scope and modules
are no longer restricted to target 100 %: floor-only rows (`target = floor`,
date `-`) are valid. Stale global, module, tier and per-capability floors fail
`--check` naming the scope or capability, recorded floor, truncated measured
share and `bound/total`. `--update-floors` validates specs, annotations/owners,
the risk registry and ratchet rows; ignoring only stale-floor diagnostics it
raises every `traceability.scenario` and risk floor to the truncated measured
share, sets floor-only rows to `target = floor` and date `-` (so a closed standard
tier records floor/target `100.0` with date `-`), keeps `tier:critical`
target `100.0` dated `2027-12-31` (a closed standard tier never disturbs
critical) and preserves ADR/reason/tier columns. During the one-time critical closeout it raises stale critical
floors to `100.0` only when the critical capability/tier is measured at 100 %
and refuses any unbound critical capability; afterwards any critical floor
below 100 fails closed in check and write modes. It refuses any other
validation error and any floor above the truncated measured share without
writing, writes both registries atomically, never rewrites
`quality/scenario-map.tsv` and is idempotent (a second run reports zero
changes). Default write mode regenerates the map only when validation has zero
errors; a non-zero summary reports `tier:critical`, `tier:standard`,
`tier:low` shares and `capabilities_below_floor` (zero on a green tree).
Unknown scopes, malformed/duplicate ratchet rows, unknown capability/scenario
annotations and duplicate `Scenario:` headings within one capability fail
`gen_scenario_map.py --check` naming the relevant values.

Every annotation source resolves statically to exactly one registered CTest
owner or one validated `ci:<id>` evidence identifier. The build-free index
parses `tests/CMakeLists.txt`, `tools/CMakeLists.txt`,
`tools/*/CMakeLists.txt` and `benchmarks/**/CMakeLists.txt`:
`add_executable` sources resolve through the test(s) whose `COMMAND` starts with
that target, `add_test` command-argument paths cover scripts, nested `bash -c`
paths and negative-compile probes (unioning duplicate `if/else` `add_test`
definitions), and shared `.hpp` test support headers resolve through the
quoted-include closure of registered test executable sources. Tool-local test
sources under `tools/` outside `tests/` and `tools/*/tests/` are scanned only
when that index resolves them to at least one registered CTest owner through
`add_executable` sources or `add_test` command paths; annotations in non-test
or unregistered tool sources are not scanned or counted, while a scanned
tool-local source with two or more owners fails closed naming the candidates.
`quality/ci-evidence.tsv` maps a narrow `ci:<id>` class to a workflow, job and
source path; `cmake/ci_evidence.py` validates the workflow file, its top-level
job key and a step `run` text invoking the path in command position, and both
traceability gates load it without PyYAML. Unresolved sources, ambiguous owners
(the candidate list is printed), duplicate `(capability, scenario)` annotations
(naming both `source:line` locations), unknown or malformed `ci:` rows and a
counted owner absent from its `quality/traceability.tsv` row all fail closed.
Provisional active-delta annotations resolve an owner and are checked for
duplicates but are not counted or row-checked until archive.

Current state (generated from the repository authorities; see
[Numeric quality summary](#numeric-quality-summary)):

<!-- quality-gates-summary:begin -->
| Field | Value |
|---|---|
| `ratchet_rows` | 68 |
| `risk_rows` | 253 |
| `risk_tiers` | critical=103;standard=100;low=50 |
| `traceability_bound_total` | 5 468 / 5 975 |
| `traceability_share_pct` | 91.51 |
| `traceability_floor_pct` | 91.51 |
| `traceability_residual` | 507 |
| `module_floor_measured` | app=92.59/92.59;recorder=100.00/100.00;tracing=97.72/97.73;com=100.00/100.00;core=94.60/94.60;canopen=100.00/100.00;exec=100.00/100.00;metrics=95.93/95.94;logging=100.00/100.00;chrono=100.00/100.00;hw=68.91/68.92;synchro=100.00/100.00 |
| `tier_floor_target_measured` | critical=100.00/100.00/2027-12-31/100.00;standard=100.00/100.00/-/100.00;low=53.99/53.99/-/53.99 |
| `scenario_map_rows` | 5 468 |
| `scenario_map_unique_annotations` | 5 468 |
| `scenario_headings_unique` | 5 975 |
| `header_closure_rows` | 42 |
| `test_size_rows` | 0 |
<!-- quality-gates-summary:end -->

`nexigen_scenario_map_selftest`
covers risk-registry missing/unknown/stale/duplicate/malformed failures,
stale global/module/tier/capability floor rejection, `--update-floors`
raising both registries with floor-only/critical target rules, preserved
reason/ADR columns, no-write on invalid input, no-lower refusal and idempotent
second run, per-capability and tier floor pass/fail, critical target
requirement, closed-standard target-100 acceptance, incomplete-standard and
low target-100 rejection, dated-target expiry with
`--today`, global/module floor-only targets below 100 %, unknown scopes,
scenario validation, tool-local/staged/provisional annotations (including
CMake-indexed tool-local test sources, ambiguous-owner rejection and non-test
tool-source exclusion), static owner resolution, branch/header ownership,
optional risk ADR column and read-only no-write failures;
`nexigen_traceability_risk_test`
(`tests/quality/traceability_risk_test.py`) binds the risk-policy scenarios
with fixture trees (registered in both Python CTest branches) including the
immediate critical floor/unbound rejections, new-critical-capability policy and
standard-tier partial floors, `nexigen_traceability_floor_ratchet_test`
(`tests/quality/traceability_floor_ratchet_test.py`) binds the four
floor-ratchet scenarios (raised floors accepted, regressions and unapproved
decreases rejected, ADR-backed standard/low decreases accepted, critical floor
decrease rejected even with an ADR, removed rows rejected) and asserts
stale-floor `--check` failure, `--update-floors` raising both registries,
critical target/date preservation and no-write refusal,
`nexigen_scenario_map_soundness_test`
(`tests/quality/scenario_map_soundness_test.py`) covers the end-to-end
soundness scenarios (including registered tool-local test sources, ambiguous
owners and non-test tool annotations),
`nexigen_critical_scenario_traceability_test`
(`tests/quality/critical_scenario_traceability_test.py`) proves the closed
critical tier (103/103 critical capabilities at 100 %, 2 699/2 699 critical
scenarios, zero unbound, all critical floors 100) and the fail-closed policy
fixtures (ADR 0128), and `nexigen_standard_scenario_traceability_test`
(`tests/quality/standard_scenario_traceability_test.py`) proves the closed
standard zero-floor tier (39/39 baseline capabilities at 100 %, 658/658
scenarios, tool-local export owner closure and fail-closed scanner/floor
fixtures; ADR 0142), and
`nexigen_standard_residual_traceability_test`
(`tests/quality/standard_residual_traceability_test.py`, 22 annotations in
both Python CTest branches) proves the closed **standard residual** tier
(14 baseline residual capabilities / 250 residual scenarios and 381 total
scenarios at 100 %, closed-standard target allow/reject fixtures,
duplicate/unresolved/stale/lowered fixtures and update-floor
transition/idempotence; ADR 0146). History of waves 1–6, risk policy, floor ratchet, stale
floor gate and disambiguation is retained in ADR 0064, ADR 0066, ADR 0067,
ADR 0069, ADR 0072, ADR 0083, ADR 0085, ADR 0087, ADR 0091, ADR 0093 and
ADR 0099, and [`docs/adr/README.md`](../adr/README.md).
The critical tier is closed at 100 % (ADR 0128): all 103 critical
capabilities are permanently locked at floor `100.0` and new critical
capabilities must start fully bound. The baseline standard zero-floor
capabilities are closed at 100 % (ADR 0142): all 39 capabilities bind all 658
scenarios, the 39 risk rows record floor `100.0`, and the raised global,
module, `tier:standard` and per-capability floors are locked without lowering.
The 14 remaining baseline residual standard capabilities are closed at 100 %
(ADR 0146): all 250 residual scenarios (381/381 total scenarios across those
capabilities) are bound, risk floors are `100.0`, and `tier:standard` is
closed at 100.00 % with floor/target `100.0/100.0` under the closed-standard
policy; its archive closeout recorded the 22 guardrail scenarios bound then
(`5 075 / 5 953 = 85.25 %`, `tier:standard` 2 154 / 2 154 = 100.00 %,
`tier:low` 222 / 1 100 = 20.18 %) with global/standard/low floors
`85.25 / 100.0 / 20.18` and `quality/definition-of-done` at `36.78`; the
quality closure below supersedes those totals.
The 20 baseline quality low-tier capabilities are closed at 100 % (ADR 0147):
all 371 residual scenarios are bound (quality low-tier 434/434 = 100.00 %
pre-archive and 436/436 after the guardrail scenarios archive), all 20 risk
rows plus the new `quality/low-tier-traceability` standard guardrail row
(20/20) record floor `100.0` with current `N/N scenarios bound` reasons
referencing ADR 0147, `quality/definition-of-done` is 89/89, and global /
`tier:standard` / `tier:low` floors are ratcheted to their truncated measured
shares (`91.51`, `100.0`, `53.99`; low remains floor-only below 100 % target).
`tests/quality/low_tier_traceability_test.py` (22 annotations, both Python
CTest branches as `nexigen_low_tier_traceability_test`) proves the repository
closure state, report/floors invariants and fail-closed annotation, owner,
floor and low-target fixtures; the remaining 507 low-tier scenarios stay
outside this wave.

Remaining partially bound capabilities are low-tier (`logview/presentation`,
examples, viewers and quality-tooling rows); `canopen/observability` and
`core/thread-management` are closed with the critical tier.

## Numeric quality summary

The fixed Fields table between the `quality-gates-summary:begin` and
`quality-gates-summary:end` markers above is the single generated summary for
traceability and registry counts. It is derived from `quality/ratchet.tsv`,
`quality/traceability-risk.tsv`, `quality/scenario-map.tsv`,
`openspec/specs/**/spec.md`, `cmake/header-closure-budget.tsv` and
`cmake/test-size-budget.tsv` (ADR 0125). Check mode is read-only and fails
closed on stale fields, missing/malformed authorities, duplicate scenario
headings and missing/duplicate/nested/unbalanced markers; each stale field is
reported as `docs/agents/quality-gates.md:<line>: <field>: documented X,
computed Y`. Regenerate only the marked region after changing an authority:

```sh
python3 cmake/check_quality_gates_docs.py --root .
python3 cmake/check_quality_gates_docs.py --root . --write
python3 cmake/check_quality_gates_docs.py --self-test
```

The gate runs in `scripts/run-quality-gates.sh` (bounded-parallel manifest),
the CI static checks and CTest as `nexigen_quality_gates_docs_gate` plus
`nexigen_quality_gates_docs_gate_selftest` (both Python branches with the
`SKIP_RETURN_CODE 77` fallback); `tests/quality/quality_gates_docs_gate_test.py`
binds all 20 scenarios of `quality/quality-gates-doc-parity`.

## Architecture quality evaluation

Architecture-quality reviews score the repository against the 14 criteria
below on an equally weighted 0–10 scale. Reviewers report every criterion as a
before/after/delta triple with three decimal places (thousandths): per-criterion
values and deltas use `X.XXX` notation, a gain is capped at `10.000` (an
improvement that reaches the ceiling reports the capped score and does not
create a positive delta beyond it), and the 14-criterion score is the arithmetic
mean `sum(after) / 14` reported to four decimal places. Criteria with no
evidence of change report `0.000` delta. Scores are evidence-based review
conclusions, not gate outputs, and each score must cite the observable
repository evidence below.

| # | Criterion | Evidence anchor |
|---:|---|---|
| 1 | Module boundaries and cohesion | Module directories under `include/nexigen/`, `cmake/layering.tsv` and the module-layer checks in `cmake/check_layering.py` |
| 2 | Dependency direction and acyclicity | Ranked dependencies in `cmake/layering.tsv`, `cmake/check_layering.py`, and the include edges / Mermaid module map in `docs/architecture.md` |
| 3 | Public API and encapsulation | Public versus `detail/` header counts and ceilings in `quality/build-budget.tsv`, `cmake/public-surface.tsv`, `cmake/header-closure-budget.tsv`, and the detail-privacy gate |
| 4 | Transport/backend replaceability | The COM backend seam (`include/nexigen/com/transport_backend.hpp`, `NEXIGEN_COM_BACKEND=iceoryx2|stub`), transport-free installed COM headers, `cmake/com-groups.tsv`, and the COM packaging/backend tests |
| 5 | Vocabulary and naming consistency | `GLOSSARY.md` / `GLOSSARY_RUS.md`, the repository naming rules, `cmake/com-groups.tsv`, and module/API naming parity tests |
| 6 | Configuration and external-contract discipline | `Validated*Config`/builder APIs and `quality/config-api.tsv` (`cmake/check_config_api.py`), plus `quality/platform-contracts.tsv`, `quality/host-metrics.tsv`, `quality/host-facts.tsv`, `quality/json-schemas.tsv` and `quality/json-schema-profiles.tsv` |
| 7 | Error handling and diagnostics | `nexigen::core::Result`/`Status` (`std::expected`) without `.value()`, `-fno-exceptions`, the ADR 0048 RTTI policy gate, structured `json_field` validation failures, and the diagnostics module |
| 8 | Observability embedding | `docs/observability-embedding.md` and ADR 0005, the telemetry paths in `docs/architecture.md`, applicable `OBS-*` scenarios, and logging/metrics/tracing contracts and boundary tests |
| 9 | Real-time, concurrency and allocation discipline | Hot-path allocation/exception/RTTI lint, lock-free and cache-line rules, the latency budget and benchmarks, and TSan/ASan matrix cells |
| 10 | Testability, coverage and traceability | `quality/ratchet.tsv`, `quality/traceability-risk.tsv`, `quality/scenario-map.tsv`, coverage floors and both coverage tiers, and bound test scenarios |
| 11 | Build and header-surface efficiency | `quality/build-budget.tsv` rows, `cmake/header-closure-budget.tsv`, `quality/header-cost.tsv` sample, and the release-bar `header-cost` row |
| 12 | Documentation and ADR/spec coherence | `docs/adr/README.md` and accepted ADRs, the generated facts regions in the architecture documents/`README.md`, OpenSpec specs/changes, `docs/agents/` references, and the docs-link/architecture-docs gates |
| 13 | Engineering gates and evidence | Enforced static gates (`scripts/run-quality-gates.sh`), coverage floors and tiers, `quality/release-bar.tsv` verdicts, full-matrix PASS with complete per-cell results (`scripts/run-test-matrix.sh`), traceability/spec/facts gates, and reproducible current evidence |
| 14 | Maintainability and evolution | Change locality/size, ADR coverage for structural decisions, shrink-only budgets/ratchets, duplication and architecture-hygiene gates, and the clear removal path for retired surfaces |

**Scored enforcement evidence versus report-only wall-time drift.** Criterion
13 is scored only from enforced evidence: static gates, coverage floors,
release-bar verdicts, full-matrix PASS and complete per-cell results,
traceability/spec/facts gates, and reproducible current evidence. Report-only
wall-time budgets (`quality/test-cycle-budget.tsv` compared through
`cmake/report_test_cycle.py`, ADR 0068 and ADR 0138) are a separate, non-scoring
diagnostic that is reported beside the score:

```text
enforced evidence:      PASS / FAIL (scored in criterion 13)
test-cycle budgets:     within / OVER (diagnostic only, never scored)
```

A report-only `OVER` warning has exit status `0`, never fails a matrix cell,
coverage tier, static gate or release bar, and must never lower criterion 13 or
the architecture-quality average. Wall-time drift stays visibly reported and is
handled by separate optimization/triage work. No evidence of a criterion
changing is scored as a `0.000` delta rather than a penalty.

**Correction note.** Prior reviews that penalized report-only test-cycle budget
`OVER` warnings after ADR 0139/0140 are withdrawn as invalid under this
rubric: the erroneous reviews lowered Engineering gates & evidence to `9.997`
(average `9.9998`) after ADR 0139 and to `9.995` (average `9.9996`) after
ADR 0140. For that state criterion 13 is `10.000` and the 14-criterion average
is `10.0000`, with the report-only budget status recorded only as a
non-scoring diagnostic.

## RTTI policy

```sh
python3 cmake/check_rtti_policy.py --root .
python3 cmake/check_rtti_policy.py --root . \
    --compile-commands build/compile_commands.json --expect-rtti ON
python3 cmake/check_rtti_policy.py --self-test
```

ADR 0048 makes RTTI a build-mode-wide contract: `-fno-exceptions` always;
COM-free builds use `-fno-rtti`, COM-enabled builds use `-frtti` for every
project TU through `nexigen_options`, with no target- or source-local override.
The script has two checks. The **production source scan** inspects tracked C++
sources under `include/`, `src/`, `tools/`, `examples/` and `benchmarks/`
(excluding `build*/`, `.git/`, `_deps/`, `third_party/`, `external/` and
`tests/`), strips comments and string/char/raw literals while preserving line
numbers, and rejects `typeid`, `dynamic_cast`, `type_info`, `bad_cast`,
`bad_typeid` and `#include <typeinfo>`/`"typeinfo"`. Violations print
`path:line: forbidden RTTI construct: <detail>` and exit 1; a clean run prints
the scanned file count. A per-line `// NX_ALLOW_RTTI <non-empty reason>` marker
is the reviewed opt-out; tests are excluded so ABI pins and negative probes can
use `typeid` under the build-mode flag. The **compile-command mode check**
(`--compile-commands PATH --expect-rtti ON|OFF`) parses `compile_commands.json`
(`arguments` or shell `command`), filters project sources under `include/`,
`src/`, `tests/`, `tools/`, `examples/` or `benchmarks/` (excluding build,
`_deps` and third-party entries), requires at least one project TU, and
requires `-frtti` with no `-fno-rtti` for `ON` or `-fno-rtti` with no `-frtti`
for `OFF`; mismatches name the file and flags and exit 1, while missing/invalid
JSON, a bad `--expect-rtti` value or `--expect-rtti` without
`--compile-commands` exit 2. Both checks run together when
`--compile-commands` is given. The source scan runs in
`scripts/run-quality-gates.sh` (and therefore the hooks and
`scripts/validate.sh`) and in the CI static checks; `nexigen_rtti_gate` (source
scan plus compile-command check) and `nexigen_rtti_gate_selftest` run in CTest
with the Python-absent `SKIP_RETURN_CODE 77` fallback, and
`tests/quality/rtti_gate_test.py` covers the failure/success matrix. The
`--self-test` covers both parts with synthetic fixtures.

## Privileged tools

```sh
python3 cmake/check_privileged_tools.py --root . --report
python3 cmake/check_privileged_tools.py --self-test
python3 tests/quality/privileged_tools_gate_test.py
```

Rule 12.1 (ADR 0102, spec `quality/privileged-tools`) makes privileged tools
registered opt-in read-only exceptions. `cmake/privileged-tools.tsv` has the
strict five-column schema `# tool<TAB>option<TAB>capabilities<TAB>read_only<TAB>adr`;
the initial row registers `tools/nexigen-probe` with `NEXIGEN_BUILD_PROBE`
default `OFF`, capabilities `CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE`,
`read_only=true` and `0102-privileged-tool-boundary.md`.

The compiler-free gate validates the strict registry (existing
`tools/<tool>` directory with `CMakeLists.txt`, option identifier,
sorted/unique allowed capability subset or `none`, `read_only=true`, accepted
ADR mentioning `privileged-tools` and the tool path, no duplicates/malformed or
stale rows); requires the option declaration to default to `OFF`; scans
production sources of every `tools/*` directory (excluding `tests/`) for
`CAP_[A-Z0-9_]+` tokens, ignoring `CAP_AMBIENT*`, `CAP_LAST_CAP`,
`CAP_IPC_LOCK` and `CAP_UNKNOWN`, failing unregistered tools and any
missing/unexpected token; rejects banned control/actuation tokens in registered
tool production sources (`cgroup.procs`, `cgroup.subtree_control`,
`cgroup.threads`, `kprobe_events`, `sysctl(`, `mount(`, `umount(`, `unmount(`,
`reboot(`, `kexec_load`, `setns(`, `unshare(`, `sethostname(`, `init_module`,
`finit_module`, `delete_module`); rejects `FILE_SET HEADERS`,
`install(DIRECTORY`, `install(FILES`, repository `include/nexigen/` references
and any `install()` other than `install(TARGETS <tool> RUNTIME ...)` (repository
header ownership under `include/nexigen/` is delegated to
`cmake/check_link_graph.py`); and requires a `tests/` directory plus
`add_test(`. Exit codes are 0 clean, 1 violation and 2 usage/read error.

The gate is in `cmake/quality_gate_runner.py` and CTest as
`nexigen_privileged_tools_gate` and `nexigen_privileged_tools_gate_selftest`
(both Python branches with the `SKIP_RETURN_CODE 77` fallback);
`tests/quality/privileged_tools_gate_test.py` binds the eight scenarios with
fixture trees and covers the initial probe row plus ignored `CAP_AMBIENT*`
constants. Traceability binds `quality/privileged-tools` to those two tests
with a `standard`/`100.0` risk floor (security-boundary gate);
`docs/agents/privileged-tools.md` is the policy and security-review checklist.

## Platform contracts

```sh
python3 cmake/check_contract_compatibility.py --root . --report
python3 cmake/check_contract_compatibility.py --self-test
python3 tests/quality/platform_contracts_gate_test.py
```

Rule 8.7 (ADR 0104, spec `quality/platform-contracts`) registers externally
visible platform contracts in `quality/platform-contracts.tsv` with the strict
seven-column schema
`# contract<TAB>owner<TAB>kind<TAB>version<TAB>source<TAB>marker<TAB>adr`.
The initial ten rows cover run-scoped service naming (`suite-channels`), status
snapshots (`suite-status-snapshot`, `phm-status-snapshot`, `sm-status-snapshot`,
`recorder-status`), binary formats (`recorder-format`, `telemetry-spool-format`,
`probe-offline-format`), the probe IPC protocol (`probe-ipc-protocol`) and the
metrics-bridge settings schema (`metrics-bridge-config`, migrated by ADR 0109
to schema-file source at version 2), all referencing
`0104-platform-contracts-compatibility.md`; `host-metric-catalog`
(`metric-catalog`, ADR 0105), `host-facts` (`host-fact-model`, ADR 0106) and
`json-schema-catalog` (`json-schema-catalog`, ADR 0107) and
`json-schema-profiles` (`json-schema-profiles`, ADR 0123) bring the registry
to 14 contracts. The
allowed kinds are `service-name`, `pod-wire`, `binary-format`, `ipc-protocol`,
`json-schema`, `metric-catalog`, `host-fact-model`, `json-schema-catalog` and
`json-schema-profiles`.

The compiler-free gate validates the strict registry (unique contract id,
module or `tools/<tool>` owner path, known kind, positive integer version,
existing repo-relative source, non-empty marker, existing ADR mentioning
`platform-contracts` and the contract id, no duplicates/malformed or stale
rows); requires each exact `marker` literal to appear in its `source`; and
compares against the committed baseline (`--baseline PATH` or
`git show <git-ref>:quality/platform-contracts.tsv`, default `HEAD`): removed
contracts fail, changed existing rows require a higher version and a different
valid ADR, version decreases fail explicitly, new rows are accepted with a
valid ADR and marker, and unchanged rows pass. Exit codes are 0 clean, 1
violation and 2 usage/read error.

The gate is in `cmake/quality_gate_runner.py` and CTest as
`nexigen_contract_compatibility_gate` and
`nexigen_contract_compatibility_gate_selftest` (both Python branches with the
`SKIP_RETURN_CODE 77` fallback); `tests/quality/platform_contracts_gate_test.py`
binds the seven scenarios with fixture trees and baseline files. Traceability
binds `quality/platform-contracts` to those two tests with a
`standard`/`100.0` risk floor; `docs/agents/platform-contracts.md` is the
policy and review checklist.

## JSON schema contracts

```sh
python3 cmake/check_json_schema_compatibility.py --root . --report
python3 cmake/check_json_contract_generated.py --root . --report
python3 cmake/check_json_schema_field_coverage.py --root . --report
python3 tests/quality/json_schema_compatibility_gate_test.py
python3 tests/quality/json_contract_generated_gate_test.py
python3 tests/quality/json_schema_field_coverage_gate_test.py
python3 tests/quality/json_schema_engine_test.py
python3 tests/quality/json_schema_runtime_test.py
python3 tests/quality/json_schema_compiled_data_test.py
python3 tests/quality/json_schema_compiled_data_ownership_test.py
python3 tests/quality/tooling_closeout_efficiency_test.py
python3 tests/quality/archive_fact_corrections_test.py
python3 tests/quality/architecture_facts_integration_test.py
```

Rule 8.7 (ADR 0107/0109, specs `quality/json-schema-contracts` and
`quality/json-schema-conformance`) keeps external JSON contracts in
`quality/json-schemas.tsv` (`# schemas_version 1`) with draft 2020-12 schema
files under `schemas/observe/` and `schemas/config/` and golden valid/invalid
examples under `schemas/examples/<schema>/`. The catalog has 28 stable schemas
(config=24, http-json=1, snapshot-json=1, sse-events=1, ui-preferences=1):
`observe-http-api`, `observe-sse-events`, `observe-host-snapshot`,
`observe-ui-preferences`, `observe-config`, `metrics-bridge-config` (v2
platform row migrated to schema source), `suite-manifest`, `logging-config`,
`file-logger-config`, `console-logger-config`, `iceoryx2-logger-config`,
`log-daemon-config`, `metric-provider-config`, `metric-daemon-config`,
`iceoryx2-metric-sink-config`, `metrics-config` (v2), `tracer-provider-config`,
`trace-daemon-config`, `iceoryx2-trace-sink-config`, `tracing-config` (v2),
`recorder-config`, `chrono-config`, `chrono-provider-config`,
`time-base-daemon-config`, `telemetry-spool-config`, `supervision-config`,
`application-config` and `probe-config` (62 valid / 114 invalid examples,
`migration_candidates=0`). ADR 0139 raises `logging-config`, `metrics-config`
and `tracing-config` to version 2 (`sinks.com`; retired `sinks.iceoryx2`
rejected with a diagnostic naming `sinks.com`), while the frozen
`iceoryx2-*` sink-config IDs/files keep neutral titles/descriptions. The
`json-schema-catalog` platform contract row carries version 1 and marker
`schemas_version 1` (14 contracts including `json-schema-profiles` after
ADR 0123). The profile registry `quality/json-schema-profiles.tsv` is the
versioned `json-schema-profiles` platform contract (version 1, marker
`schema_profiles 1`, ADR 0123): `parse_profiles` accepts any positive
`# schema_profiles N`, and `check_json_schema_enforcement.py` synchronizes its
version/source/marker/accepted ADR with the contract row and enforces a
baseline-aware semantic ratchet (`--baseline`/`--git-ref`, default `HEAD`;
absent git baseline skips): changed/added/removed profile rows require a higher
version plus a new ADR-backed row, version decrease/removal/marker drift and
malformed headers fail closed.

The compiler-free compatibility gate validates the strict catalog, schema
metadata/local refs/keyword subset, every golden example through the shared
stdlib-only engine `cmake/json_schema_engine.py`, `json-schema` platform-row
version agreement and legacy migration candidates, and baseline structural
compatibility from `--baseline`/`--git-ref`: breaking changes require a higher
schema version and a new accepted ADR, additive optional changes pass at the
same version, removed rows/version decreases fail. Exit codes are 0 clean, 1
violation and 2 usage/read error.

`cmake/generate_json_schema_contracts.py` (111 lines, CLI facade) generates
deterministic build-tree-only C++ descriptor tables and a manifest under
`tools/json-contracts/` from the catalog via the shared engine; its private
bounded modules are `json_contract_model.py` (190 lines, constants/paths/maps/
line metrics), `json_contract_compiler.py` (428, schema/profile compilation),
`json_contract_render.py` (518, C++/manifest rendering) and
`json_contract_guard.py` (439, token/ceiling/drift guards), with the acyclic
DAG model <- compiler/render/guard <- facade and ceilings helper <=600 /
facade <=200 (ADR 0127); `cmake/check_json_contract_generated.py`
checks committed output freshness, manifest/descriptor/catalog parity and
inventory counts. `nexigen_json_contract_support` is tool-test-only (no
installed headers, no rank row); conformance CTests
`nexigen_json_schema_conformance_tests` (COM-free compatible) and
`nexigen_observe_json_schema_conformance_tests` (observe builds) validate real
production emitters/parsers through the descriptors. The
`quality/json-schema-contracts` and `quality/json-schema-conformance`
capabilities bind all scenarios with `standard`/`100.0` risk floors; both
gates are in `cmake/quality_gate_runner.py` and both Python branches of
`tests/CMakeLists.txt` (`nexigen_json_schema_compatibility_gate`,
`nexigen_json_schema_compatibility_gate_selftest`,
`nexigen_json_contract_generated_gate`,
`nexigen_json_contract_generated_gate_selftest`,
`nexigen_json_schema_engine_test`, `SKIP_RETURN_CODE 77` fallback).
`docs/agents/json-schemas.md` and
`docs/agents/json-schema-conformance.md` are the policy, parity, migration,
probe-authoring and review checklists (ADR 0107, ADR 0109). ADR 0110 adds
private owner-generated production validators for the 24 `config` schemas
(integrated into their owner parser translation units) and the field-coverage
manifest `quality/json-schema-field-coverage.tsv` + probe registry
`tests/contracts/fixtures/field-coverage-probes.tsv` enforced by
`cmake/check_json_schema_field_coverage.py` and
`nexigen_json_schema_field_coverage_gate` / `_selftest` (both Python CTest
branches, skip-return-77 fallback); capability
`quality/json-schema-production-validation` binds 24/24 scenarios with a
`standard`/`100.0` floor, and
`docs/agents/json-schema-production-validation.md` documents the production
workflow (ADR 0110). ADR 0111 adds the strict validation-profile registry
`quality/json-schema-profiles.tsv`, generated profile validators and
lowercase normalizers, consumed validation results with bounded structured
diagnostics, `parser-partial` coverage/probes and
`cmake/check_json_schema_enforcement.py`; capability
`quality/json-schema-enforcement` binds 23/23 scenarios (standard/100.0) and
`docs/agents/json-schema-enforcement.md` documents the enforcement workflow.
ADR 0123 consolidates the validation engine into one hand-written private
runtime declared in existing `include/nexigen/core/json_field.hpp` and defined
once in `src/core/json_field.cpp`. ADR 0126 pairs each generated owner header
with a compiled unit: declaration-only `src/<owner>/generated/json_schema_validation.hpp`
(headers 390 lines, ceiling 800) declares symbols and includes the shared
runtime, while `src/<owner>/generated/json_schema_validation.cpp` (units 5 426 lines,
ceiling 8 000, combined 5 816) owns the `constexpr` tables and out-of-line
definitions (`engine_copies=0`). `check_json_contract_generated.py` reports
per-owner `header=`/`source=` paths plus
`production_runtime=nexigen/core/json_field.hpp;
production_engine_copies=0; production_header_lines=390;
production_unit_lines=5426; production_lines=5816` and rejects missing shared
include/alias, declarations/definitions, tables/bodies in headers and inline
engine tokens in either output; `quality/json-schema-runtime` binds 20/20
scenarios at floor 100.0 via `tests/quality/json_schema_runtime_test.py`, and
`quality/json-schema-compiled-data` binds 20/20 via the split surface
`tests/quality/json_schema_compiled_data_test.py` (12 scenarios) and
ownership `tests/quality/json_schema_compiled_data_ownership_test.py` (8
scenarios), both at most 500 lines with shared
`tests/quality/json_schema_compiled_data_support.py` (197 lines, no tests);
`nexigen_json_schema_compiled_data_ownership_test` is registered in both
Python CTest branches with `SKIP_RETURN_CODE 77` (ADR 0127). `source_cpp` is
276, public headers stay 480/534/54 and `header_ratio` is 480/557 =
0.8618 (lowered with ADR 0145). The tooling
ceilings (helper <=600, facade <=200, split compiled-data/test files <=500)
and the new capability `quality/tooling-closeout-efficiency` (5 requirements
/ 20 scenarios, standard/100.0) are bound by
`tests/quality/tooling_closeout_efficiency_test.py` (428 lines) and
`tests/quality/archive_fact_corrections_test.py` (493 lines), both registered
in both Python CTest branches with timeout 120 and skip-77 (ADR 0127).
Documentation record integrity (ADR 0134/0135) is guarded by
`tests/quality/documentation_integrity_test.py` (20 scenarios, <=500 lines,
registered in both Python CTest branches with timeout 120 and skip-77): it
restores both archived baselines (`retire-nexigen-hub` and
`docs-record-integrity`), validates ledger successors, rejects
unknown/preflight successors, checks the 3 572-row ledger (`1 084 + 96 + 97 + 98 + 98 + 99 + 99 + 100 + 101 + 102 + 102 + 103 + 208 + 105 + 106 + 106 + 107 + 107 + 108 + 108 + 109 + 109 + 110 + 110` final
closeout snapshots, zero preflight, ADR 0137/0138/0139/0140/0141/0142/0143/0144/0145/0146/0147), freezes pre-existing archives with a
modified-only `--diff-filter=M` diff, checks post-hub TODO/risk/traceability
prose, and verifies ADR 0134/0135/0136/0137/0138/0139/0140/0141/0142/0143/0144/0145/0146/0147 and facts.
Quick architecture hygiene (ADR 0129) is guarded by
`tests/quality/quick_architecture_hygiene_test.py` (20 scenarios, registered in
both Python CTest branches with timeout 120 and skip-77): it checks the single
`_ident` owner in `json_contract_model.py`, `Timestamp::now()`'s shared
`Chrono_clock_gettime` fault hook with no public test global, current
positive-floor risk reasons (no `measured 0/` claim), ADR/CHANGELOG/TODO text
and closeout records. Low-risk public-surface retirement (ADR 0130) is guarded
by `tests/quality/public_surface_retirement_test.py` (20 scenarios, registered
in both Python CTest branches with timeout 120 and skip-77): it folds the two
com helper headers into `event_header.hpp`/`event_consumer.hpp`, demotes
`synchro/detail/sync_faults.hpp` to COM-only definitions support, and keeps
`public_headers` at 480 with `public-surface.tsv` at zero rows. Hub retirement (ADR 0133) is guarded by `tests/quality/retire_nexigen_hub_test.py` (20 scenarios, registered in both Python CTest branches with timeout 120 and skip-77); public-surface exception closure (ADR 0131) remains guarded by `tests/quality/public_surface_exception_closure_test.py`. COM transport backend seam (ADR 0136) is guarded by `tests/quality/com_transport_backend_test.py` (20 scenarios, <=500 lines, registered as `nexigen_com_transport_backend_test` in both Python CTest branches with timeout 120 and skip-77); packaging probes compile installed headers/consumers without iceoryx2 include paths, smoke-test `-DNEXIGEN_COM_BACKEND=stub`, and verify the bundled private backend config/archives (ADR 0140).

## Host metric catalog

```sh
python3 cmake/check_host_metrics_catalog.py --root . --report
python3 tests/quality/host_metric_catalog_gate_test.py
```

Rule 8.7 (ADR 0105, spec `observe/host-metric-catalog`) keeps the
host-observable metric contract in `quality/host-metrics.tsv` with
`# catalog_version N` and seven columns
`# metric<TAB>kind<TAB>unit<TAB>source<TAB>labels<TAB>status<TAB>owner`.
The initial catalog has 87 rows (`l1=37`, `l2=29`, `self=19`, `probe=2`)
covering `kL1Catalog`, `kSelfNames`/`kSelfSuffixes`, probe-state mapping and
probe L2 literals; all 87 are `stable` and owned by
`tools/nexigen-metrics-bridge` (L1/self/probe) or `tools/nexigen-probe` (L2).
`host-metric-catalog` is the `metric-catalog` platform contract row with
version `1` and marker `catalog_version 1`.

The compiler-free gate validates the strict catalog schema (metric regex and
uniqueness, kind/unit/source, ordered unique label subset including
`source,entity`, status and existing owner), extracts emitted bridge
descriptors/names and probe L2 string literals, compares them two-way with
exact L1 kind/unit equality, requires a higher `catalog_version` for removed or
changed rows compared with `--baseline`/`git show <git-ref>:<registry>` and
synchronizes the catalog version/marker with the `host-metric-catalog`
platform-contract row. Exit codes are 0 clean, 1 violation and 2 usage or read
error.

The gate is in `cmake/quality_gate_runner.py` and CTest as
`nexigen_host_metric_catalog_gate` and
`nexigen_host_metric_catalog_gate_selftest` (both Python branches with the
`SKIP_RETURN_CODE 77` fallback);
`tests/quality/host_metric_catalog_gate_test.py` binds the seven scenarios with
fixture trees and baselines. Traceability binds `observe/host-metric-catalog` to
those two tests with a `standard`/`100.0` risk floor;
`docs/agents/host-metrics-catalog.md` is the schema and review checklist.

## Host facts

```sh
python3 cmake/check_host_facts.py --root . --report
python3 tests/quality/host_facts_gate_test.py
```

Rule 3.7 (ADR 0106, spec `tools/host-facts`) keeps the canonical host-fact
inventory in `quality/host-facts.tsv` with `# facts_version N` and eight
columns
`# fact<TAB>kind<TAB>unit<TAB>source<TAB>bridge_metric<TAB>observe_path<TAB>status<TAB>owner`.
The initial registry has 71 facts: 37 one-to-one bridge L1 mappings, 46
observe mappings (12 shared plus 34 observe-only) and 28 `kHostSources`
read-only sources; all rows are `stable` and owned by `tools/host-facts`.
`host-facts` is the `host-fact-model` platform contract row with version `1`
and marker `facts_version 1` (contracts 11 -> 12).

The compiler-free gate validates schema/uniqueness, one-to-one bridge L1
coverage and kind equality, source-registry references and descriptors,
observe-path roots/leaves, adapter includes/links and no direct procfs/sysfs
access, read-only shared sources, unregistered emitted bridge metrics,
baseline `facts_version` bumps for breaking row changes and synchronization
with the `host-facts` platform-contract row. Exit codes are 0 clean, 1
violation and 2 usage/read error.

The gate is in `cmake/quality_gate_runner.py` and CTest as
`nexigen_host_facts_gate` and `nexigen_host_facts_gate_selftest` (both Python
branches with the `SKIP_RETURN_CODE 77` fallback);
`tests/quality/host_facts_gate_test.py` covers fixture trees and the real
tree is checked by `nexigen_host_facts_gate`. Traceability binds
`tools/host-facts` to the shared/bridge/observe/gate tests with a
`critical`/`100.0` risk floor; `docs/agents/host-facts.md` is the policy and
review checklist.

## Module layering

```sh
python3 cmake/check_layering.py --root .
```

`cmake/layering.tsv` declares one integer rank per module (`module<TAB>rank<TAB>note`).
A file under `include/` or `src/` may include only its own module and strictly
lower-ranked modules; a file under `include/`, `src/` or `tools/` may not include
another module's `detail/` header (a tool may use the `detail/` of the module it
wraps, the installed definitions-support rows in `cmake/definitions-support.tsv`
are allowed support exceptions, and `core/detail` is counted instead of
forbidden). A missing or invalid registry fails the gate closed instead of
using an empty allowlist (ADR 0051). It also rejects a
runtime type or affinity operation declared under `include/nexigen/core/`
(`CpuSet`, `ThreadSpec`, `ThreadApplyReport`, `WorkerThread`, `SpscRingBuffer`,
`ShardPool`, `pin_self`, `self_affinity`); comments are stripped before the
match, so a doc mention is not a violation (ADR 0024). The check prints one
`file:line: ...` line per violation.

Pre-existing violations live in `cmake/layering-baseline.tsv`
(`file<TAB>line<TAB>rule<TAB>include<TAB>deadline<TAB>reason`). A new violation
fails, a baseline row whose violation is gone fails as stale (delete it), and a
row past its deadline fails. `core-detail-count` rows are per-module ceilings;
they may only shrink, a row whose module no longer includes
`nexigen/core/detail/` fails as stale (so the count rule is symmetric: an
include without a row and a row without an include both fail), and a second row
for one module fails as a duplicate. The baseline now holds no rows: the file
contains only its header line. A marked shim header additionally needs a row in
`quality/shim-budget.tsv` (`module<TAB>count<TAB>deadline<TAB>reason`): a module
above its count fails, an unlowered row after a removal fails as stale, and a
non-zero row past its deadline fails. The table starts and ends at zero; adding
a shim is a reviewed, dated edit. The gate runs in `scripts/run-quality-gates.sh`
(and thus both hooks and `scripts/validate.sh`), in CI next to the other static
gates, and as the `nexigen_layering_gate` CTest entry, all with the same inputs.

To add a module, create `include/nexigen/<module>/` and add its row to
`cmake/layering.tsv`; an unranked directory under `include/nexigen/` fails the
check. Changing a rank is a one-line, reviewed edit of the same table. The
decision record is `docs/adr/0015-module-layering.md`.

## Layering review rules

```sh
python3 cmake/check_layering_review_rules.py --root .
python3 cmake/check_layering_review_rules.py --self-test
```

Mechanizes the objective reviewed rules in `docs/agents/architecture-rules.md`
(ADR 0076) with no baseline or exception file: exit 0 is clean, 1 is a
violation, and 2 is a missing or invalid input. Masking strips comments with
raw strings and digit separators handled while preserving line numbers; rules
2.5 and 3.4 also mask string/char literals, whereas rule 2.8 keeps string
literals so a library string naming a sibling daemon is caught.

- **Rule 2.5:** no `int main(` under `include/nexigen/` or `src/`, and no
  `main.cpp`/`main.cc` under `include/` or `src/`; diagnostics name file, line
  and rule (`library code defines an entry point`).
- **Rule 2.8:** module code under `include/nexigen/<module>/` or
  `src/<module>/` may not name a sibling daemon. The complete reviewed map
  covers all 22 `tools/nexigen-*` directories: `hw` owns `nexigen-canmon`,
  `nexigen-canrx`, `nexigen-canrx-hw`, `nexigen-cantx`, `nexigen-cantx-hw`,
  `nexigen-canvbus` and `nexigen-canview`; `chrono` owns `nexigen-chronod`;
  `exec` owns `nexigen-em` and `nexigen-exec`; `logging` owns `nexigen-logd`
  and `nexigen-logview`; `metrics` owns `nexigen-metricsd`;
  `nexigen-metrics-bridge` maps to `metrics`; `phm` owns `nexigen-phmd`;
  `recorder` owns `nexigen-recd`, `nexigen-export` and `nexigen-videoview`;
  `sm` owns `nexigen-sm`; `tracing` owns `nexigen-traced`; `runtime` owns
  `nexigen-probe`; and tool-local `nexigen-observe` maps to the non-module
  owner `observe`. The 10 shared entries are cross-checked against
  `check_layering.TOOL_MODULES`; an unknown tool directory or stale entry fails
  closed (exit 2). Own wrapping daemon names pass.
- **Rule 3.4:** a `namespace detail` block must be nested under
  `nexigen::<module>` (or deeper) for a module row in `cmake/layering.tsv`;
  global `namespace detail`, `nexigen::detail` and foreign top-level detail
  fail, while nested `nexigen::<module>::detail` remains allowed.

The gate runs in `scripts/run-quality-gates.sh` immediately after
`check_layering`, as a fail-closed `timed layering_review_rules` step in
`scripts/validate.sh`, in CI as `Check layering review rules`, and as CTest
`nexigen_layering_review_rules_gate` (whole tree) and
`nexigen_layering_review_rules_gate_selftest` (script `--self-test` plus
`tests/quality/layering_review_rules_gate_test.py`), with the Python-absent
`Skipped` (exit 77) fallback pair. It reports
`layering-review-rules: ok (864 file(s), 3 rule(s) checked)` on the clean tree.
The decision record is ADR 0076.

## Architecture documentation parity

```sh
python3 cmake/check_architecture_docs.py --root .
python3 cmake/check_architecture_docs.py --root . --check-change-facts <dir>
```

The gate checks the authorities against the published documents (ADR 0015 rule
1.5, ADR 0042 rule 1.9 and ADR 0081):

- **Ranks.** `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview-rus.md` and `docs/project-overview.md` must state every
  ranked module exactly once in `R<n>` notation with its real rank from
  `cmake/layering.tsv`; an `L<n>` cell states that the rank table is the only
  numbering.
- **Generated facts regions.** `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview-rus.md`, `docs/project-overview.md` and `README.md`
  each contain exactly one `<!-- architecture-facts:begin -->` ..
  `<!-- architecture-facts:end -->` region with the canonical table computed
  from tracked files: `modules` (`cmake/layering.tsv`), `headers_total` /
  `headers_public` / `headers_detail` (`include/nexigen/` `.hpp`/`.h`, split by a
  `detail` path segment), `source_cpp` (`src/**/*.cpp`), `cli_tools`
  (`tools/nexigen-*` directories), `capabilities` / `requirements` /
  `scenarios` (`openspec/specs/**/spec.md` and `### Requirement` /
  `#### Scenario` lines), `adrs` (`docs/adr/NNNN-*.md`, excluding
  `docs/adr/README.md`) and `archived_changes` (directories under
  `openspec/changes/archive/`). A stale value fails with document, line, key
  and both values; missing, duplicated, nested or unbalanced markers fail
  separately. `python3 cmake/check_architecture_docs.py --root . --write`
  rewrites only existing regions and refuses a document without markers;
  `python3 cmake/check_architecture_docs.py --root . --show-facts` prints the
  computed table. Check mode never writes.
- **ADR index.** `docs/adr/README.md` is required with a `## ADR index` table;
  every actual `docs/adr/NNNN-*.md` file must appear exactly once with no
  missing, duplicate, stale or unknown entry, and every relative markdown link
  in the README (including the curated area map) must resolve. Errors name
  `docs/adr/README.md`, the ADR filename and the problem.
- **Specification hygiene.** `openspec/specs/**/spec.md` is scanned with
  fence-aware OpenSpec 1.14.3 parsing: a missing, empty or placeholder
  `## Purpose` (leading `TBD`/`TODO` marker or the archive placeholder
  sentence) fails naming `path:line`, and a requirement body over 500
  characters fails naming `path:line` and the requirement title.
- **Module table metadata.** Where a table declares `Цель`/`Target`,
  `Тип`/`Type` or `Заголовки`/`Headers`, cells must match the primary target in
  `cmake/link-targets.tsv`, the `add_library(<target> <TYPE>)` declaration in
  `CMakeLists.txt`/`src/**/CMakeLists.txt` (excluding `ALIAS`), and the module's
  header count under `include/nexigen/<module>/` (detail included). Missing or
  ambiguous target/type fails; a rank-only layer table needs only ranks.
- **Diagram.** The `docs/architecture.md` mermaid map places every module under
  the subgraph naming its rank (only standalone `core` carries its rank in the
  label, `core · ранг 0`), and its module arrows (`-->`/`-.->`) must equal the
  direct module-to-module include edges computed from all headers under
  `include/nexigen/` (guarded optional headers included). A missing edge fails as
  `missing edge A -> B` and an extra edge as `extra edge A -> B`; the
  `tools/*` pseudo-node and its arrows are ignored.
- **Platform configuration.** `check_platform_config` parses the
  `openspec/config.yaml` `Namespace & Directory Mapping` rows without PyYAML:
  the module set must exactly equal `cmake/layering.tsv`, every row must map
  `nexigen::<module>` to an `include/nexigen/<module>/` path, every module in
  the layering authority must be present, and missing, extra, duplicate or
  malformed rows fail with `openspec/config.yaml:<line>` and the module name.
  Any case-insensitive legacy platform-generalization claim in the file fails
  naming the file, line and forbidden token. The Linux-only Tier 1/Tier 2
  contract itself is documented in `docs/platform-support.md` and ADR 0141 and
  checked by `tests/quality/platform_support_test.py`.
- **Change facts.** Every active change carrying `expected-facts.tsv` must have
  its `before` value equal computed facts, and every archived change carrying
  `expected-facts.tsv` must match computed facts via `after`, a valid legacy
  `amendment.md`, or a matching latest row in
  `quality/archive-fact-corrections.tsv` (see Archive facts verification).
  Legacy archives without the file remain accepted, malformed ledger data
  fails closed globally, and `--write` refuses while any active or archived
  change-fact error exists.

`--self-test` covers the text-parser, facts-region, ADR-index,
specification-hygiene and platform-config failure modes (including the
README-excluded ADR count and valid/missing/extra/duplicate/malformed module
rows plus the forbidden platform claim); the synthetic tree scenarios in
`tests/quality/architecture_docs_gate_test.py` exercise stale, missing,
duplicated, nested and unbalanced regions, `--write` idempotence and refusal,
wrong/absent/ambiguous target and type, wrong header counts, missing and extra
diagram edges, tools arrows, rank/placement regressions, platform-config
negative fixtures, active and archived change facts, valid archived
amendments, matching/stale/malformed archive-fact corrections ledger rows,
malformed archived expected-facts files, and the
`quality/architecture-facts` scenarios (long requirement, placeholder Purpose,
ADR index mismatch). `tests/quality/platform_support_test.py` (<=500 lines,
registered in both Python CTest branches as
`nexigen_platform_support_test` with `LABELS "quality" TIMEOUT 120` and the
`SKIP_RETURN_CODE 77` fallback) binds the twelve `quality/platform-support`
scenarios: tier documentation consistency, fail-closed non-Linux guard
text/behavior, Linux x86-64 configure availability, Base/Full/Stub profile
guarantees, config-map synchronization and negative fixtures, existing config
markers and active documentation truthfulness.
`tests/quality/architecture_facts_integration_test.py` verifies the
entrypoints on a temporary copy of the tree: the shared runner and the CTest
gate command both fail on the same stale fact or stale archived change (and
pass after a valid amendment/reference), and `.githooks/pre-commit` blocks a
staged stale document. The gate runs in `scripts/run-quality-gates.sh`, the
hooks, `scripts/validate.sh` and as the `nexigen_architecture_docs_gate` /
`nexigen_architecture_docs_gate_selftest` /
`nexigen_architecture_facts_integration_test` CTest entries beside the layering
gate. CI runs `openspec validate --specs --strict` in the `openspec` job.

### Archive facts verification

Every active change MUST carry `expected-facts.tsv` in its change directory with
header `# fact<TAB>before<TAB>after` and one non-negative integer row for each
canonical fact key (`modules`, `headers_total`, `headers_public`,
`headers_detail`, `source_cpp`, `cli_tools`, `capabilities`, `requirements`,
`scenarios`, `adrs`, `archived_changes`). The normal architecture-docs check
(`python3 cmake/check_architecture_docs.py --root .`, invoked by
`scripts/run-quality-gates.sh`, the git hooks, CTest and `scripts/validate.sh`)
enforces this for every active change directory under `openspec/changes/<slug>`:
a missing or malformed file fails naming the full path
(`openspec/changes/<slug>/expected-facts.tsv`) and parser row or missing key;
a valid file whose `before` value differs from the computed fact fails naming
the change path, fact, expected `before` and actual value. The same gate also
validates every archived change under `openspec/changes/archive/<date>-<slug>`
that carries `expected-facts.tsv`: matching `after` values pass, a mismatch
passes with a valid amendment (rules in item 3) or a matching latest
`amendment.md`-equivalent row in `quality/archive-fact-corrections.tsv`, and
malformed archived files or ledger rows fail closed naming the
archive-relative path/row/missing key or ledger path/line/cell. Archived
legacy changes without the file remain accepted. `--write` refuses to rewrite
any fact region while any active or archived change-fact error exists.
`--check-change-facts <dir>` remains the read-only selected-change phase
comparator (active before/after or archived after/amendment/ledger
verification) run during close-out. The ledger has exact header
`# archive_fact_corrections 1` parsed by `cmake/archive_fact_corrections.py` and 16 columns
`archive/date/status/successor/reason` plus the 11 canonical fact columns;
rows are append-only (multiple snapshots per archive allowed, latest row wins,
exact duplicates rejected), every archive must name an existing
`openspec/changes/archive/<date>-<slug>` with `expected-facts.tsv`, dates are
ISO, status is `accepted`, successor must resolve to an active change
directory under `openspec/changes/<successor>` or an archived change name
equal to `<successor>` or ending in `-<successor>` (unknown/preflight
successors fail closed naming path/line/successor) and every fact is a
non-negative integer. ADR 0134 authorized the one-time removal of 92
unresolvable `retire-nexigen-hub-preflight` rows (894 → 802 data rows) and
the restoration of the archived `retire-nexigen-hub` `expected-facts.tsv`
`before` column to its creation-commit baseline; ADR 0135 authorized the
restoration of the archived `docs-record-integrity` `expected-facts.tsv`
`before` column (`247/1903/5840/132/424` capabilities/requirements/scenarios/
ADRs/archived changes, structural facts unchanged) and recorded the final
closeout wave (802 → 895 → 989 data rows: 92 `retire-nexigen-hub`, 93
`docs-record-integrity` and 94 `fix-record-integrity-closeout` snapshots,
zero preflight rows, all successors resolving); ADR 0136 added 95
`com-transport-backend-seam` snapshots (989 → 1 084), ADR 0137 adds 96
`refresh-release-bar-evidence` snapshots (1 084 → 1 180) and ADR 0138 adds
97 `test-cycle-budget-triage` and 196 `com-telemetry-neutral-names` snapshots (1 180 → 1 473), ADR 0140 adds 198
`bundle-iceoryx2-private-config` snapshots (1 473 → 1 671), the `architecture-quality-rubric` archive closeout adds 100 snapshots (1 671 → 1 771) and the `optimize-quality-test-cycle` archive closeout adds 101 snapshots (1 771 → 1 872) and the `platform-support-and-build-profiles` implementation/archive closeout adds 204 snapshots (1 872 → 2 076) and the `refresh-quality-evidence-hygiene` archive closeout adds 103 snapshots (2 076 → 2 179) and the `close-standard-scenario-traceability` archive closeout adds 208 snapshots (2 179 → 2 387) and the `refresh-header-efficiency-evidence` archive closeout adds 105 snapshots (2 387 → 2 492) and the `decompose-tool-monoliths` implementation closeout adds 106 snapshots (2 492 → 2 598) and its archive closeout adds 106 snapshots (2 598 → 2 704) and the `split-phmd-supervision` implementation/archive closeout adds 214 snapshots (2 704 → 2 918) the `decompose-tool-monoliths-wave2` implementation closeout adds 108 snapshots (2 918 → 3 026) and its archive closeout adds 108 snapshots (3 026 → 3 134), the `close-standard-residual-traceability` implementation closeout adds 109 snapshots (3 134 → 3 243) and its archive closeout adds 109 snapshots (3 243 → 3 352) the `close-low-tier-quality-traceability` implementation closeout adds 110 snapshots (3 352 → 3 462) and its archive closeout adds 110 snapshots (3 462 → 3 572), zero preflight. The
ledger stays append-only thereafter, the post-archive freeze check uses a modified-only
`git diff --name-only --diff-filter=M b2fba659 -- openspec/changes/archive`
diff so newly added archives are ignored while unauthorized edits fail, and
`--self-test` on both helpers covers active/archived/unknown/preflight
successor cases.

1. **Before completing close-out tasks or archiving:** run
   `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/<slug>`.
   It exits 0 only when computed facts match `before` and prints the expected
   `after` values (the state `--write` will produce after archive); a mismatch
   exits 1 naming the fact, expected `before` and actual value. Active changes
   never accept an amendment.
2. **After archive:** refresh the generated fact regions with
   `python3 cmake/check_architecture_docs.py --root . --write`, then run
   `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/archive/<date>-<slug>`.
   It exits 0 when computed facts match `after`; otherwise it exits 1 with each
   fact mismatch and any amendment errors. The same check runs for every
   archived change in the normal architecture-docs static gate after each
   archive.
3. **Mismatch, amendments and ledger:** an archived mismatch passes when the
   archived change has a non-empty `amendment.md` containing a
   `Date: YYYY-MM-DD` line, a `Status:` line, a structured start-of-line fact
   entry `<fact>: <actual>` or `<fact> = <actual>` for every mismatched fact
   (optional `-`/`*` bullet and markdown backticks/bold; case-insensitive,
   underscores or spaces in the fact name; prose mentions and wrong values do
   not count), and an exact `amendment.md` filename/path reference token from
   at least one of `proposal.md`, `design.md` or `tasks.md` (a bare filename,
   relative or directory-prefixed path, or markdown link counts; substrings
   such as `old-amendment.md` or `amendment.md.bak` do not); or it has a
   matching latest row in `quality/archive-fact-corrections.tsv` (all
   mismatched facts equal the row's actual values; an older row cannot bypass
   a stale latest row and a matching row is reported as `corrected by
   quality/archive-fact-corrections.tsv`). Otherwise the check exits 1 naming
   every failed condition and the normal gate fails naming the archive path,
   mismatched fact, amendment reasons and ledger reason. Missing/malformed
   `expected-facts.tsv` or malformed ledger data, invalid change paths and
   combining `--check-change-facts` with `--write` exit 2 without writing;
   malformed archived files or ledger rows also fail the normal gate without
   writing.
4. **Post-archive spec restructures:** splitting, renaming or removing
   requirements or scenarios is a new change with its own spec delta. If such a
   restructure is folded into an archived change after the fact, the archived
   change MUST carry an append-only `amendment.md` (or matching latest ledger
   row) recording the actual facts and the restructure, and every stale
   expected-fact line MUST be annotated with the actual value and a pointer to
   that amendment or ledger; never leave a stale expected number unqualified.
5. **Immutability:** archived delta specs and as-planned expectations stay
   historical; current `openspec/specs/` is authoritative for merged behavior.
6. **Archived task tails:** `openspec validate --archived --strict` MUST stay green. An
   archived change whose remaining unchecked task is already complete or
   superseded is closed by marking that task `[x]` with a short evidence note
   (archive commit, follow-up change, or re-verified gate) appended to the task;
   never delete the task or leave the archive red.
7. **Successor archive check:** at each close-out/archive, run
   `python3 cmake/check_architecture_docs.py --root . --check-change-facts`
   on the immediately preceding archived change(s) whose `after` facts are
   affected by the new archive (at minimum the previous archive, plus any
   recent archive whose `scenarios`/`requirements`/`archived_changes`
   after-values moved). If drift exists, either append a legacy `amendment.md`
   to the affected archive with `Date:`, `Status:`, structured `<fact>:
   <actual>` lines for every mismatched key and an exact `amendment.md`
   reference from its `proposal.md`/`design.md`/`tasks.md`, or record one
   append-only full-snapshot row per unresolved archive in
   `quality/archive-fact-corrections.tsv` with
   `python3 cmake/record_archive_fact_corrections.py --root . --write
   --successor <slug> --date YYYY-MM-DD` (default read-only check reports
   unresolved archives and exits 1; malformed ledger/date/successor or an
   unknown/preflight successor exits 2 without writing; `--write` appends
   sorted rows atomically, is idempotent and never edits
   `openspec/changes/archive/`), all in the same commit as the new archive;
   verify both with `--check-change-facts`. The normal architecture-docs
   static gate (`scripts/run-quality-gates.sh`, hooks, CTest and
   `scripts/validate.sh`) enforces every archived `expected-facts.tsv`,
   amendment and corrections ledger, so successor corrections must be present
   in the same commit and a stale tail fails the gate instead of relying on
   discipline.

## Spec consistency

```sh
python3 tests/quality/spec_consistency_test.py [--root .]
python3 tests/quality/spec_consistency_test.py --self-test
```

The compiler-free gate `nexigen_spec_consistency_test` (ADR 0084) binds
authoritative spec statements to their recorded authorities: the release bar
is the twelve named gates returned by `cmake/release_bar.py::gates()` in
order (`quality/definition-of-done`, with no stale ten-gate/`9.5` wording);
the `app/compile-surface` closure budgets 60/112/85, public-header ceiling 480,
`json_direct_carriers` 6 and `header_closure_over_50` 0 match
`cmake/header-closure-budget.tsv` and `quality/build-budget.tsv`; and
`quality/public-surface` states `at most 480` with no dated target.
Failures name the spec path and the authority mismatch; the `--self-test`
synthetic fixture verifies diagnostics without a compiler or build tree.

## Docs drift

```sh
python3 cmake/check_docs_links.py --root .
python3 cmake/check_docs_links.py --self-test
```

`cmake/check_docs_links.py` is the mechanical guard for the documentation sync.
It audits active prose documents (`README.md`, `TODO.md`, `GLOSSARY*.md`,
top-level `docs/*.md`, `docs/agents/*.md`, `docs/articles/**/*.md` and
`docs/safety/**/*.md`) for local
Markdown links, backticked path tokens and forbidden legacy identifiers, and
audits normative specifications (`openspec/specs/**/*.md`) for local Markdown
links and forbidden legacy identifiers. Backticked path tokens in normative
specifications are intentionally not resolved because specifications legitimately
quote retired or hypothetical paths and include-style header names. Closed `[x]`
`TODO.md` entries and the historical files named in
`cmake/docs-drift-allowlist.txt` are skipped. Local Markdown links are checked
outside fenced code blocks (relative to the document, with external schemes,
fragment-only anchors, globs and placeholders skipped); backticked
source/documentation path tokens with a documented extension and a `/` are
resolved against the repository root, `include/`, `include/nexigen/` and the
document directory (with placeholders, globs, URLs and external dependencies
skipped), and forbidden legacy identifiers come from the documentation-sync name
mapping. Findings print deterministically as `path:line: kind: detail`; a
non-allowlisted finding exits non-zero and a clean run prints the checked
document count.

The allowlist is one reviewed TSV file, `cmake/docs-drift-allowlist.txt`
(`kind<TAB>pattern<TAB>reason`), with narrow kinds for historical files,
runtime-generated artifacts, external dependencies, illustrative example paths
and contextual term exceptions (synchro runner terminology, canonical
execution-manager manifest keys and the illustrative `quality/docs-drift`
specification scenario naming forbidden tokens as examples). A missing or
malformed allowlist fails closed and names the path and row. The gate is
stdlib-only and read-only; it runs in `scripts/run-quality-gates.sh` (and
therefore the hooks, `scripts/validate.sh` and the CI static checks) and is
registered in CTest as `nexigen_docs_links_gate` and
`nexigen_docs_links_gate_selftest` with the Python-absent skip fallback. The
fixture scenarios live in `tests/quality/docs_drift_gate_test.py`.

### Word documentation exports

`scripts/regenerate-rus-docs.py` is the reproducible offline helper that
converts paired `docs/*-rus.md` sources to Word 97 `.doc` binaries. Its
`--self-test` check (rendering, pair discovery, command construction and OLE2
validation without LibreOffice) is registered in CTest as
`nexigen_regenerate_rus_docs_selftest` in the `quality` label, with the
Python-absent skip fallback.

The `docs/*-rus.doc` binaries are **not** regenerated by fast gates or CI, and
no gate invokes LibreOffice. After changing any `docs/*-rus.md`, run
`python3 scripts/regenerate-rus-docs.py` manually as a **release-checklist**
step, then commit the regenerated paired `docs/*-rus.doc` files. Missing
`soffice` fails with a diagnostic naming LibreOffice before modifying any
target; the `--self-test` CTest entry needs no LibreOffice.

## Detail privacy

```sh
python3 cmake/check_detail_privacy.py --root .
python3 cmake/check_detail_privacy.py --root . --report   # list every pair
```

A header under `include/nexigen/<module>/` that is not itself under a `detail/`
directory is public: it is installed and a consumer may include it. Such a
header may not include a header under a `detail/` directory of the **same**
module — `detail/` is private to the module and to the package, except for the
installed definitions-support rows declared once in
`cmake/definitions-support.tsv` (ADR 0051; currently twelve rows: four `both`
and eight `com_only`, including the four COM-only synchro support headers from
ADR 0053/0130 and the COM-free tracer provider support header from ADR 0090,
each with owner, ADR and reason). They are excluded from the
public `FILE_SET HEADERS`; `both` rows install in both COM modes and `com_only`
rows only with COM. The check prints one `file:line: from -> to` line per pair;
a cross-module `detail/` include remains the layering gate's rule and also
reads the same registry.

"Public" is the ownership map produced by `cmake/check_link_graph.py` when
`cmake/link-targets.tsv` and the module file sets are readable; a tree without
ownership falls back to the path rule (not under `detail/`).

Pre-existing pairs live in `cmake/detail-api-baseline.tsv`
(`public_header<TAB>detail_header<TAB>deadline<TAB>reason`, plus a
`# ceiling<TAB>N` comment). A new pair fails, a row whose include is gone fails
as stale (delete it), a row past its deadline fails, and a row beyond the
committed ceiling fails — so adding a violation back is rejected, not merely
reviewed, and the list only shrinks. The include scanner and the deadline rules
are shared with `cmake/check_layering.py`. The gate runs in
`scripts/run-quality-gates.sh` (and thus both hooks and `scripts/validate.sh`),
in CI next to the module-layering step, and as the
`nexigen_detail_privacy_gate` CTest entry, all with the same inputs;
`nexigen_detail_privacy_gate_selftest` covers the failure modes and the CTest
entry reports skipped when Python is unavailable.

Packaging smoke (`tests/packaging/smoke_test.sh`) parses
`cmake/definitions-support.tsv` with Bash/awk (no Python dependency) and checks
that exactly the rows allowed for the build's COM mode are installed; it fails
on any extra or missing `detail/` file. It also verifies the self-contained COM
package boundary (ADR 0140): the iceoryx2 prefix has the private
`libiceoryx2_cxx.a`/`libiceoryx2_ffi_c.a` archives and iceoryx2 license/notice
files, no `find_dependency(iceoryx2-cxx)`, no public iceoryx2 headers, shared
libraries, `iceoryx2-*Config.cmake` files or `iceoryx2-cmake-modules`, and
configures/links/runs consumers with `iceoryx2-cxx` disabled; the stub prefix
has no private target or iceoryx2 artifacts; installed COM headers are
byte-identical to their shared sources across backends.
`tests/quality/install_surface_test.py`
loads the shared Python parser and asserts the installed set equals the public
ownership set plus the registry rows allowed for the COM build. The packaging
consumer `tests/packaging/consumer/metrics_meter.cpp` creates metrics through
the installed `metrics/detail/meter_impl.hpp` and runs in both COM modes.

Delete the module's rows when the last include goes. The install rule already
excludes `detail/` (change `module-surface`), except the
`cmake/definitions-support.tsv` rows (ADR 0051), so there is no per-module
switch to wait for. The decision record is
`docs/adr/0020-install-public-surface.md`.

## Link graph

```sh
python3 cmake/check_link_graph.py --root .
```

The include graph is the truth; this gate keeps the declared CMake link graph
in agreement with it. `cmake/link-targets.tsv` is the reviewed
`target<TAB>module<TAB>role` map for every `nexigen_*` library target
(`primary`, `secondary`, or `ignore` for infrastructure such as
`nexigen_options`). A `nexigen_*` target without a row, a row whose target
CMake no longer declares, and a row naming an unknown module each fail.

For every module M the gate evaluates three rules:

- **include without link** -- every module a file of M includes must be
  reachable through declared links. An include from `include/` needs a
  propagating (`PUBLIC`/`INTERFACE`) edge; an include from `src/` accepts any
  edge. Reachability starts from all of M's targets (secondaries such as
  `nexigen_logging_com` included) and continues through the primary target of
  another module and its same-module sub-area chain (for example an INTERFACE
  umbrella such as `nexigen_exec` reaching its exported
  `exec_manifest`/`exec_state_control`/`exec_supervision` sub-targets).
- **link against rank** -- a declared edge between two modules must point
  strictly downward in `cmake/layering.tsv`; third-party links
  (`Threads::Threads`, `nexigen::_com_backend_iceoryx2`, `iceoryx2-cxx::...`)
  are ignored (the installed wrapper is a nexigen-namespaced private imported
  interface target, ADR 0140).
- **link without include** -- a direct module-to-module link that no include of
  the linking module justifies is reported. Transitive necessity is not
  modelled; a link that a final link step actually needs is kept and
  baselined with a reason.

Pre-existing mismatches live in `cmake/link-graph-baseline.tsv`
(`module<TAB>dependency<TAB>rule<TAB>kind<TAB>count<TAB>deadline<TAB>reason`).
`kind` is `hdr`, `src` or `-`; `count` is the include-line ceiling for
`include-without-link` and `1` for the link rules. A new mismatch fails, a row
whose mismatch is gone fails as stale (delete it), a count above or below the
recorded value fails (lower the row), and a row past its deadline fails. Rows
may only be added or raised at the gate's introduction, never afterwards.

**Ownership closes the module-level blind spot.** Every header under
`include/nexigen/` is listed by exactly one target in a `FILE_SET HEADERS` (or
is an internal source of that target for `detail/`). An include in a header is
resolved against the owning target's links: a public file set requires a
propagating (`PUBLIC`/`INTERFACE`) link, an internal header accepts any
visibility, and a sibling target of the same module cannot satisfy it unless
the owning target links that sibling (a downward same-module sub-area include
passes; an upward or missing link fails as include without link with the owning
target named). The same-module target graph must be acyclic; an INTERFACE
umbrella propagates through its exported sub-area targets. All sub-area targets
have `secondary` rows in `cmake/link-targets.tsv`, carry `EXPORT_NAME` export
properties and install from their public file sets. An unowned, doubly-owned,
wrong-module header, a target cycle, or a `${...}`/`$<...>` entry in `FILES`
fails the gate. Includes from `src/`, `tools/`, `tests/` and `examples/` keep
module granularity. The ownership map is emitted as JSON with `--json` for
`install-public-surface` and other readers. See ADR 0019 and ADR 0046.

The gate parses `target_link_libraries` statically (multi-line calls, comments,
the union of `if()` branches) so it needs no configured tree and runs in the
hooks. It fails loudly when a `nexigen_` target appears inside a variable or
generator expression it cannot read. The gate runs in
`scripts/run-quality-gates.sh` (and thus both hooks and `scripts/validate.sh`),
in `scripts/validate.sh`, in CI next to the layering step, and as the
`nexigen_link_graph_gate` CTest entry, all with the same inputs. The self-test
is `nexigen_link_graph_gate_selftest`. When Python is unavailable the CTest
entry reports skipped instead of passing. The decision record is
`docs/adr/0017-link-graph-gate.md`.

## JSON-free headers

```sh
python3 cmake/check_json_free.py --root .
```

`cmake/json-free-headers.txt` lists headers, relative to `include/nexigen/`,
whose transitive project-include closure must never reach the full
`nlohmann/json.hpp` parser. A forward declaration (`nlohmann/json_fwd.hpp`) is
allowed: it is cheap and is how a compiled vocabulary pair is declared
(ADR 0031). Names include the JSON-free vocabulary (`core/error_code.hpp`,
`core/enum_engine.hpp`), the two core vocabulary headers whose JSON pair is
compiled (`core/result.hpp`, `core/log_level.hpp`), the hot-path core headers
(`spsc_ring_buffer`, `shard_pool`, `thread_management`, `affinity`) and every
header the migration proved parser-free. A listed header that reaches the
parser fails with the shortest include chain; a listed path that no longer
exists fails as stale (drop the line); a new header joins the list once it
proves it never reaches the parser (a direct `nlohmann/json_fwd.hpp` include is
acceptable when the pair is defined in a compiled unit).

Membership is the contract, not a directory rule: most headers legitimately
define a per-type JSON pair by mandate. To add a header, rewrite its carrier
include from `result.hpp` to `error_code.hpp` (and `enum_traits.hpp` to
`enum_engine.hpp`), or move the pair's definition to `src/<module>/` and declare
it with `json_fwd`, build all trees, then add its line. A converted header joins
the list only when its *whole* project closure is parser-free; a header that
still reaches `app/supervision_settings.hpp`, `core/settings_io.hpp` or another
keeper joins only with the optional parser program (ADR 0035). The gate runs
in `scripts/run-quality-gates.sh`, CI next to the layering step, and as the
`nexigen_json_free_gate` CTest entry; `nexigen_json_free_gate_selftest` covers
the failure modes. The decision records are
`docs/adr/0016-json-free-vocabulary.md`,
`docs/adr/0031-json-out-of-line-core.md`,
`docs/adr/0032-json-out-of-line-modules.md`,
`docs/adr/0033-json-out-of-line-wave-2.md`,
`docs/adr/0034-json-out-of-line-wave-3.md`,
`docs/adr/0035-json-out-of-line-wave-4.md` and
`docs/adr/0059-compile-surface-wave3.md` (see
[`docs/adr/README.md`](../adr/README.md)). The current JSON-free list has
209 entries (pruned from 241 by removing the 21 removed headers covered by
ADR 0122, the single `runtime/thread_management_json.hpp` parser carrier and
the 10 retired hub headers covered by ADR 0133).

## com vocabulary/transport split

```sh
python3 cmake/check_com_dependencies.py --root .
```

`cmake/com-groups.tsv` classifies every header under `include/nexigen/com/`
as `vocabulary` (ADR 0136 retired the `transport` group): all 64 rows must be
vocabulary, and no installed COM header may reach `iox2/iceoryx2.hpp` or
`nlohmann/json.hpp` through its project closure. The same gate scans every
installed header under `include/nexigen/` (all 534 public and
definitions-support headers) for direct or transitive `<iox2/...>` includes,
`namespace iox2` blocks and non-comment lowercase `iox2` tokens, printing
`file:line` diagnostics and the shortest include chain. An unlisted COM
header, a listed header that no longer exists, a transport-group row and an
unknown group all fail closed.

`cmake/com-vocabulary-baseline.tsv` remains a dated allowance shape
(`header<TAB>include<TAB>deadline<TAB>reason`, plus `# ceiling 0`), but the
committed baseline has zero data rows; a baseline row or ceiling above zero
fails. The gate runs in `scripts/run-quality-gates.sh`, CI, and as the
`nexigen_com_dependencies_gate` CTest entry;
`nexigen_com_dependencies_gate_selftest` covers the failure modes (unlisted
header, transport include, chain through an installed header, token/namespace
line diagnostics, stale/expired/over-ceiling baseline). The decision records
are `docs/adr/0025-com-compiled-units.md` and
`docs/adr/0136-com-transport-backend-seam.md`; the `com/transport-backend`
capability test is `nexigen_com_transport_backend_test` (20 scenarios,
`tests/quality/com_transport_backend_test.py`, <=500 lines).

## Header closure budget

```sh
python3 cmake/check_header_closure.py --root . --report
```

`cmake/header-closure-budget.tsv` lists public facades, relative to
`include/nexigen/`, and the maximum number of other project headers their
transitive `#include` closure may reach. The header itself is not counted.
ADR 0122 pruned the registry from 42 to 40 rows by removing the two stale rows
for the removed app policy umbrella and runtime affinity helper headers; ADR
0132 appended two rows at 49 each (`app/application_events.hpp`,
`logging/com_logger.hpp`). The public-facade rows include
`app/application.hpp` ≤ 50 (measured 24), `app/telemetry_core.hpp` ≤ 15
(measured 7), `metrics/meter.hpp` (measured 11, budget 12, target ≤ 20),
`metrics/metric_provider.hpp` (measured 19, budget 21, target ≤ 30),
`metrics/detail/meter_impl.hpp` (measured 37, budget 37, target ≤ 60), the
`app/detail/` definitions-support rows (`application_impl_state.hpp` budget 60
measured 42; `application_impl_definitions.hpp` 112/103;
`application_instruments_definitions.hpp` 85/72; `telemetry_core_impl.hpp`
80/75; plus `com_policy_impl.hpp` 141/113 and `policies_impl.hpp`
129/110), the
synchro declaration surfaces `synchro/sync_generator.hpp` /
`sync_consumer.hpp` / `sync_runner.hpp` (budget ≤ 50 each; measured 33/42/44;
ADR 0053, ADR 0075) and their COM-only support headers
`synchro/detail/sync_generator_impl.hpp` (budget 89, measured 76),
`sync_consumer_impl.hpp` (77/75) and `sync_runner_impl.hpp` (86/83; ADR 0065,
ADR 0077, ADR 0122), the CAN bridge rows `hw/can/com/can_receiver.hpp` and
`can_transmitter.hpp` (36 each, budget 43; ADR 0079), the parser-free rows
`metrics/metric_record.hpp` 17, `metrics/metric_snapshot.hpp` 21,
`metrics/instrument_helpers.hpp` 24, `tracing/span_record.hpp` 8,
`tracing/tracer.hpp` 14, `tracing/scoped_span.hpp` 12,
`tracing/composite_trace_sink.hpp` 14, `exec/instance/detail/instance_stop.hpp`
7 and `exec/control/detail/execution_time_monitor.hpp` 19 (ADR 0059, ADR 0062,
ADR 0065). The tool-only `CanClient` header left the installed library surface
for `tools/can-support` and has no row (ADR 0044). A row whose closure grows
fails; a row naming a missing header fails as stale. Raising a row is a
reviewed edit with a reason, like the ratchet. The gate runs in
`scripts/run-quality-gates.sh`, CI next to the JSON-free step, and as the
`nexigen_header_closure_gate` CTest entry;
`nexigen_header_closure_gate_selftest` covers the failure modes. The decision
record is `docs/adr/0018-application-compile-surface.md` (extended by ADR 0046,
ADR 0050, ADR 0053, ADR 0059, ADR 0062, ADR 0065, ADR 0075, ADR 0077, ADR 0079,
ADR 0089, ADR 0090 and ADR 0132; see [`docs/adr/README.md`](../adr/README.md)).
The registry now holds **42** budgeted headers; ADR 0090 retired the two
temporary size-budgeted rows (`tracing/tracer_provider.hpp` measured 34 and
`metrics/exponential_histogram.hpp` measured 23) after splitting both headers,
and the existing `metrics/instrument_helpers.hpp` row records its measured
closure 24.

## Header-size budget

```sh
python3 cmake/check_header_size.py --root . --report
python3 tests/quality/header_size_gate_test.py
```

Rule 7.2's ~1 000-line review threshold is enforced by this deterministic,
build-free gate (ADR 0089). `cmake/header-size-budget.tsv` lists headers
relative to `include/nexigen/` with an exact line ceiling, a review deadline
and a reason, plus a `# ceiling` row-count cap that is now `# ceiling 0` with
no data rows (ADR 0090 split the last two oversized headers:
`tracing/tracer_provider.hpp` 1 157 → 823 with
`tracing/detail/tracer_provider_impl.hpp` 361, and
`metrics/exponential_histogram.hpp` 1 146 → 643 with
`metrics/instrument_helpers.hpp` 128 → 632). Any header under `include/nexigen/`
(public or `detail/`) above 1 000 lines needs a row; with `# ceiling 0` every
future exception fails as unlisted and there is no row to waive. A header at
exactly 1 000 lines passes. A listed header may not
grow above its ceiling, may not shrink below it while remaining over 1 000
lines without lowering the ceiling in the same change, becomes stale at 1 000
lines or fewer, and fails after its deadline. A missing, duplicate or malformed
row, a row count different from `# ceiling`, or a size-budgeted header without
a `cmake/header-closure-budget.tsv` row fails closed with the header and counts
in the diagnostic. The gate runs in `scripts/run-quality-gates.sh`, CI and the
hooks through the `quality_gate_runner.py` manifest, and as the
`nexigen_header_size_gate` CTest entry;
`nexigen_header_size_gate_selftest` covers the six spec scenarios and positive
boundaries with temporary fixture trees. The release bar's twelve gates and
the build-budget rows stay unchanged; sampled timing remains corroborating
evidence (ADR 0060).

## Test-source size budget

```sh
python3 cmake/check_test_size.py --root . --report
python3 tests/quality/test_size_gate_test.py
```

Rule 7.7's 1 500-line threshold is enforced by this deterministic, build-free
gate (ADR 0095). `cmake/test-size-budget.tsv` covers `.cpp`/`.hpp` sources
under `tests/` and `tools/*/tests/` with an exact line ceiling, a review
deadline and a reason, plus a `# ceiling` row-count cap. The initial registry
recorded all **15** measured files over 1 500 lines at their ceilings
(40 543 lines combined, `# ceiling 15`, deadline `2027-03-31`); splitting the
two largest suites removed their rows and left **13 rows / `# ceiling 13`**;
wave 2 (`split-test-suites-wave2`, ADR 0096) reduced the registry to **nine
rows**; wave 3 (`split-test-suites-wave3`, ADR 0124) split the final nine
suites and retired the registry to **`# ceiling 0` with no rows**. The file is
now exactly its header plus `# ceiling 0`; the gate remains active for any
future over-threshold source. A new over-threshold file without a row, growth
above its ceiling, a shrink below the ceiling while still over 1 500 lines
without lowering it, a stale row at or below 1 500 lines, an expired deadline,
a row count above `# ceiling`, and malformed, duplicate, out-of-scope or
empty-reason rows all fail with file, count and deadline diagnostics. A source
at exactly 1 500 lines passes. The gate is in `scripts/run-quality-gates.sh`,
CI and the hooks through `quality_gate_runner.py`, and is registered as
`nexigen_test_size_gate` plus `nexigen_test_size_gate_selftest` in both Python
branches of `tests/CMakeLists.txt`; the self-test covers the six spec
scenarios, positive boundaries, `tools/*/tests/` scope and fixture split
preservation. The eight-cell matrix and coverage tiers stay unchanged; the
release bar's twelve gates stay unchanged. `tests/quality/
test_suite_retirement_test.py` (`nexigen_test_suite_retirement_test`) binds
the 20 wave-3 scenarios.

## Header prints

```sh
python3 cmake/check_header_prints.py --root .
```

Headers under `include/nexigen/` must not call `fprintf`, `printf`, `puts` or
`std::cerr`; cold-path failures return diagnostics and the CLI prints them. A
header must also never include a `.cpp`, `.cc` or `.c` file: template
definitions a consumer must see are delivered as a definitions-support header
(installed, but outside the public set), not as a source inside a header. The
gate runs in `scripts/run-quality-gates.sh`, CI and as the
`nexigen_header_prints_gate` CTest entry; `nexigen_header_prints_gate_selftest`
covers the failure modes for both rules. The decision records are ADR 0018
(print rule) and ADR 0022 (source-include rule).

## Module namespace

```sh
python3 cmake/check_module_namespace.py --root .
```

Every top-level namespace block opened by a header under
`include/nexigen/<module>/` must be `nexigen::<module>` or a sub-namespace of
it. `std` blocks (the mandated `std::formatter` specialisations) are allowed by
construction, and a `nexigen::core` block is allowed only when it contains
nothing but `EnumTraits` specialisations. A header that opens any other
namespace needs a row in
`cmake/module-namespace-exceptions.tsv` (`header<TAB>namespace<TAB>reason`); the
file is shrink-only, so a stale row fails. The gate runs in
`scripts/run-quality-gates.sh`, CI and as the `nexigen_module_namespace_gate`
CTest entry; `nexigen_module_namespace_gate_selftest` covers the wrong
namespace, the allowed blocks, a listed exception and a stale row. It reports
`Skipped` when Python is unavailable. The decision record is ADR 0026.

`shrink-module-namespace-exceptions` (ADR 0075) shrank the exception file
25 → 11 rows by replacing 14 cross-module namespace blocks with existing
owning-module headers (`app/application.hpp` metrics/tracing;
`app/application_ports.hpp` com; `app/telemetry_layout.hpp` metrics/tracing;
`canopen/observability/detail/runtime_metrics.hpp` metrics; synchro
consumer/generator/runner com/metrics; `hw/can/com` receiver/transmitter com).
`com/pubsub/node.hpp` now carries the module-local
`com::EventConsumerSet` forward declaration so `sync_runner.hpp` keeps its
`wait_set()` signatures without opening `nexigen::com`. The 11 remaining rows
are the deliberate cases: `app/application.hpp` com; `app/telemetry_identity.hpp`
logging/metrics/tracing; `app/app_settings.hpp` tracing; `app/telemetry_core.hpp`
chrono/logging/metrics/tracing; `core/serialization_mandate.hpp` `nexigen`;
and `metrics/metric_provider.hpp` runtime. The gate reports
`ok (11 exception(s))`.

## Viewer duplication

```sh
python3 cmake/check_viewer_duplication.py --root .
python3 cmake/check_viewer_duplication.py --self-test
```

`tools/viewer-common/` owns the code the desktop viewers share
(`nexigen_viewer_common` for GUI-free state, including the `PaneSpec` pane
descriptor and `process_cpu_ns()` process CPU-time helper, and
`nexigen_viewer_common_ui` for the theme and splash under the GUI gate). Every
viewer keeps its own fixed pane table and headless golden pane-list test. A
viewer that carries a file the layer owns has re-forked it: the gate compares each `tools/nexigen-<viewer>/` file by
basename with the shared payload under `include/nexigen/viewer/` and `src/`
(so `ui/theme.cpp` finds `src/theme.cpp`), and by exact relative path for
everything else (the per-viewer `CMakeLists.txt`). A pair is allowed only with a
reason in `cmake/viewer-duplication-exceptions.tsv`
(`viewer<TAB>path<TAB>reason`); the file is shrink-only, so a stale row fails. A
viewer reference to a `nexigen/viewer/<file>` header the layer no longer ships
also fails. The gate runs in `scripts/run-quality-gates.sh`, CI and as the
`nexigen_viewer_duplication_gate` CTest entry;
`nexigen_viewer_duplication_gate_selftest` covers the copy, the recorded
exception, the missing reason, the stale row, the unknown viewer and the missing
shared header. It reports `Skipped` when Python is unavailable. The decision
record is ADR 0027.

## Public surface

```sh
python3 cmake/check_public_surface.py --root .
python3 cmake/check_public_surface.py --root . --report   # classification
```
A public-path header whose declarations live in a `detail` namespace is a
promoted helper. It stays installed only when one of its declared names appears
in another public header **of the same module**, or when it has a row in
`cmake/public-surface.tsv` (`header<TAB>module<TAB>reason<TAB>deadline`).
Backer resolution is module-scoped: same-named detail types declared in another
module are distinct C++ entities and do not make a helper part of the shared
signature surface (for example `core::json_schema::SchemaDescriptor`
versus `com::schema::SchemaDescriptor`, ADR 0123). Rows are shrink-only: a row whose header is
no longer public, or whose deadline passed, fails. Headers that declare in the
module's public namespace are API by construction and need no row. The current registry is header-only with 0 data rows for 480 public headers; the former structural rows were retired by ADR 0130 and ADR 0131 (ADR 0077, ADR 0082, ADR 0086, ADR 0098, ADR 0112). The gate runs
in `scripts/run-quality-gates.sh`, CI and as the `nexigen_public_surface_gate`
CTest entry; `nexigen_public_surface_gate_selftest` covers the unlisted, expired,
stale signature-backed and module-mismatch cases. The decision record is ADR 0023.

`nexigen_configure_equivalence` compares a configured tree's library targets
with `tests/quality/fixtures/configure-baseline-com.tsv` or
`configure-baseline-nocom.tsv`. Every module target's sources, include
directories, definitions, options, links and PCH must match. The comparison is
configuration independent where it must be: optional viewer targets and the
global `nexigen_options` compile options (compiler warning set, sanitizers, LTO)
are ignored because they legitimately differ per tree, and build-tree dependency
paths are normalised to `${BUILD}`. The fixture is per COM setting; configuring
a canonical COM or COM-off tree regenerates it. Because `nexigen_options`
compile options are ignored here, the RTTI mode is verified separately:
`nexigen_rtti_gate` (`cmake/check_rtti_policy.py --compile-commands`) requires
every project compile command to carry `-frtti` for COM ON or `-fno-rtti` for
COM OFF in both configured trees, with no extra ignored baseline rows.

## Change-cycle (inner) loop

Use targeted commands per edit; the heavy tiers below are milestones/CI only
and never run concurrently (AGENTS.md). Run `clang-format -i` on every changed
C++ file immediately after the edit, before any build or test:

```sh
clang-format -i <changed files>
cmake --build build-verify --target nexigen_<module>_tests -j 64
ctest --test-dir build-verify -j 64 -R '^nexigen_<module>_tests$' --output-on-failure
# or run the test binary directly:
./build-verify/tests/nexigen_<module>_tests
```

`scripts/validate.sh --tier module --modules <m1,m2>` is the pre-commit
wrapper: it runs the static gates (~5–7 s), then the affected module targets
and CTest. Every tier runs static gates and `clang-format --dry-run --Werror`
over the working set first and fails fast (`VALIDATION RED` before any build
or test) when one of them fails, so a formatting or gate error never pays for
a heavy build, coverage or matrix run. `tests/quality/validate_script_test.py`
locks this fail-fast contract along with the tier ordering. The shared static gate ladder (`scripts/run-quality-gates.sh`, also
`pre-commit`/`pre-push`) takes ~3.1 s with bounded parallelism (default
`min(4, CPU count)`, `NEXIGEN_GATE_JOBS=1` for serial behaviour); it runs
`check_architecture_docs` and `check_test_scheduling` first, reports output in
fixed manifest order and lets the first failing gate in manifest order decide
the verdict (ADR 0080).

Schedule properties express intent through `cmake/TestScheduling.cmake`:
`nexigen_test_mutual_exclusion(...)` sets `RESOURCE_LOCK
"nexigen-heavy-com"` only and lets heavy e2e/example tests overlap unrelated
tests, while `nexigen_test_exclusive(...)` adds `RUN_SERIAL TRUE` and is
reserved for the nine timing/latency/affinity tests in
`quality/run-serial-allowlist.tsv` (enforced by `check_test_scheduling.py`;
raw `RUN_SERIAL` outside the helper fails). ADR 0138 removed the isolated
temp-directory-only `nexigen_packaging_tests` from the shared heavy-COM lock
(keeping its assertions/labels/timeout), bounded its nested stub build
(`nexigen_com` target, `-j 4`, nice 19, CTest `PROCESSORS 32`), reserved
`PROCESSORS 64` for the CPU-bound `nexigen_com_dependencies_gate_selftest`,
and pinned `nexigen_can_client_tests` via `PROCESSOR_AFFINITY TRUE` to remove
its main/worker ring-fill race; `nexigen_com_tests` keeps its shared lock.
`--tier ci` runs the static gates, Debug build+CTest and the existing
Release/ASan/TSan trees sequentially (~4.6 min measured; no clang-tidy). Run
`--tier tidy`, the coverage tiers (~3.5/6 min steps) or the full eight-cell
matrix (~21 min measured, budget rows in `quality/test-cycle-budget.tsv`) only
at milestones; measured changes are recorded in ADR 0080 and ADR 0138.

## Hooks

- `pre-commit` — `clang-format --dry-run --Werror` over the staged C++ files,
  then the static gates over the whole tree.
- `pre-push` — the same static gates over the whole tree (no build, no
  formatter).

The hooks and `scripts/validate.sh` share the same runner:
`scripts/run-quality-gates.sh`; the runner delegates the independent gates to
the bounded-parallel, deterministic-output `cmake/quality_gate_runner.py`
(28 checks, `check_architecture_docs` and `check_test_scheduling` first,
ADR 0080).

## Heavy tiers

These tiers are optional locally and run in CI nightly or on a separate job.
Every one of them is documented so the local command reproduces the CI verdict.

### Full test matrix

```sh
scripts/run-test-matrix.sh -j 64
```

`quality/test-matrix.tsv` is the canonical eight-cell manifest:
`debug-{nocom,com}` (Debug + `NEXIGEN_ENABLE_FAULT_INJECTION=ON`),
`release-{nocom,com}` (Release + `NEXIGEN_NATIVE_ARCH=ON` +
`NEXIGEN_STRICT_LATENCY_TESTS=ON`; LTO from `Optimizations.cmake`),
`tsan-{nocom,com}` (`RelWithDebInfo` + `NEXIGEN_ENABLE_TSAN=ON`) and
`asan-{nocom,com}` (Debug + `NEXIGEN_ENABLE_ASAN=ON` with
`ASAN_OPTIONS=detect_leaks=1:abort_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:print_summary=1`). Each pair
runs once with `NEXIGEN_ENABLE_COM=OFF` and once with `ON`.

The runner configures a dedicated tree under `build-matrix/<config>`, builds it
with `-j 64`, and runs the full registered CTest suite with
`-j 64 --output-on-failure`, strictly one cell at a time and never in the
background. Logs are `<build-tree>/matrix-{configure,build,ctest}.log`; the
per-cell verdict TSV is written to `build-matrix/test-matrix-summary.tsv` and
printed at the end. Live progress is flushed to stdout while the matrix runs:
a matrix header, each `[i/8]` cell header, `configure`/`build`/`ctest` started
and `PASS`/`FAIL` lines with elapsed seconds, and `still running (Ns)`
heartbeats every `--progress-interval` seconds (default `10`). Default
fail-fast stops at the first failing cell and leaves later cells `NOT RUN`;
`--keep-going` runs every cell and still exits non-zero if any fails. A cell
passes only on exit 0 with a parsed CTest summary showing `0 tests failed out
of N` and `N > 0`; a missing summary, zero-test run, failed step or missing
manifest cell is red and names the cell. `--list` prints the rows, `--dry-run`
prints all commands without executing or creating files, and `--self-test`
covers manifest validation. `NEXIGEN_ICEORYX2_SOURCE_DIR` is forwarded to COM
cells as `-DFETCHCONTENT_SOURCE_DIR_ICEORYX2`.

This is the local authoritative 2x4 Debug/Release/TSan/ASan x
COM/COM-free matrix; `scripts/validate.sh --tier ci` stays the faster outer loop
(static gates, Debug plus the existing configured trees, all sequential;
clang-tidy analysis is the separate `--tier tidy` entrypoint, not part of the
ci tier — ADR 0080). `tests/quality/validate_script_test.py` locks the
`validate.sh` contract down with stub `cmake`/`ctest`: sequential fixed-order
execution, default `-j 64` propagation, ci-tier analyzer compatibility,
fail-fast on static-gate/format errors before any build, and a missing
configured tree failing red by name. `build-matrix/` is ignored by the
`build-*/` rule and kept by `scripts/clean.sh`.

**Report-only wall-time budgets.** `quality/test-cycle-budget.tsv` records a
planning ceiling for the eight matrix cells and the two coverage tiers with
the strict grammar `# scope<TAB>budget_s<TAB>target_date<TAB>adr` (positive
integer seconds, ISO date or `-`, existing `docs/adr/` file or `-`; ADR 0068).
Compare the latest measurements with:

```sh
python3 cmake/report_test_cycle.py --root .
python3 cmake/report_test_cycle.py --self-test
```

The helper reads `build-matrix/test-matrix-summary.tsv` (`config`/`wall_s`)
and the coverage logs' last `Total Test time (real) = N sec`, prints
`scope<TAB>measured_s<TAB>budget_s<TAB>status` (`within`, `OVER`, `SKIP`),
prints `unknown`/`SKIP` for missing observations, and prints a report-only
warning for an `OVER` while still exiting `0`. It exits `2` only on malformed
budget/usage (`--budget`, `--matrix-summary`, `--coverage-log`,
`--coverage-com-log` override the defaults). `nexigen_test_cycle_report_selftest`
runs the compiler-free self-test in CTest. **No timing gate:** the helper is
never wired into `scripts/run-quality-gates.sh`, `release_bar.py`, the matrix
runner's exit status or any failing gate, and an overrun never fails a cell,
tier, gate or release bar. Current ceilings (planning references only, refreshed
by ADR 0138 from the final clean 2026-12-30 matrix/coverage measurement; the
ADR 0080 remeasure is superseded):

| Scope | Budget (s) |
|---|---:|
| `debug-nocom` | 66 |
| `debug-com` | 270 |
| `release-nocom` | 64 |
| `release-com` | 262 |
| `tsan-nocom` | 90 |
| `tsan-com` | 309 |
| `asan-nocom` | 68 |
| `asan-com` | 312 |
| `coverage` | 185 |
| `coverage-com` | 456 |

Final ADR 0138 measurement (2026-12-30): measured walls `debug-nocom` 57,
`debug-com` 234, `release-nocom` 55, `release-com` 227, `tsan-nocom` 78,
`tsan-com` 268, `asan-nocom` 59, `asan-com` 271 s (matrix wall sum 1 249 s,
down from the clean pre-optimization baseline 1 323 s), coverage CTest real
160.21 / 396.13 s; 10/10 rows report `within` against the ceilings above,
with the formula `ceil(measured_s × 1.15)` and warning-only overrun semantics
unchanged (ADR 0068/0138).

Post-optimization confirmation (2026-12-31, after `optimize-quality-test-cycle`):
clean sequential matrix walls `debug-nocom` 53, `debug-com` 236,
`release-nocom` 52, `release-com` 229, `tsan-nocom` 74, `tsan-com` 271,
`asan-nocom` 58, `asan-com` 274 s (matrix wall sum 1 247 s; pre-optimization
baseline `84/280/84/282/118/358/86/319 s`, sum 1 611 s), coverage CTest real
159.78 / 395.47 s, and clean Debug soak repeats 53 s (COM-free) and
236/232 s (COM); `report_test_cycle.py` reports 10/10 scopes `within` the
unchanged ADR 0138 ceilings, so `quality/test-cycle-budget.tsv` and the
warning-only semantics are unchanged.

### Sanitizers

```sh
scripts/validate.sh --tier sanitize --j 64
```

Configures `build-sanitize` with `-DNEXIGEN_ENABLE_ASAN=ON` (the target links
`-fsanitize=address,undefined`), builds the full tree, and runs the whole suite
with `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`. The CI `ASan+UBSan` matrix
entry runs the same configuration and environment. No extra tooling is needed.

### clang-tidy

```sh
# pinned analyzer (x86_64-linux wheel; see cmake/tidy-toolchain.txt)
python3 -m venv .venv-tidy
.venv-tidy/bin/pip install clang-tidy==19.1.0.1

scripts/validate.sh --tier tidy --j 64
# or point the tier at an already installed binary
NEXIGEN_CLANG_TIDY=.venv-tidy/bin/clang-tidy scripts/validate.sh --tier tidy --j 64
```

Configures `build-tidy` with Clang and `-DNEXIGEN_ENABLE_COM=ON`, builds the
tree (tests and tools included so their headers are instantiated), and runs
`cmake/check_tidy.py --scope all` over every `src/`, `tests/` and `tools/`
translation unit. The script uses the compilation database, so `include/`
findings surface through the TUs that include them.

`--tier tidy` is the sole local analyzer entrypoint; `--tier ci` deliberately
does not invoke clang-tidy against the GCC build tree (ADR 0080).

**The analyzer is pinned.** `cmake/tidy-toolchain.txt` records the package, the
version to install and the expected `--version` string. The gate fails *before
analyzing* when the running `clang-tidy` reports a different version, names both
versions and prints the install command above. CI installs the same wheel into
`$RUNNER_TEMP/tidy-venv`; `scripts/validate.sh` forwards `NEXIGEN_CLANG_TIDY`
when it is set and otherwise uses the `PATH` binary, which the version check then
policies.

**Precompiled headers are parsed from source.** A PCH records the branch of the
compiler that built it, so a distro-built PCH is unreadable by the vanilla wheel
even at the same LLVM version. The gate copies the compilation database to a
temporary directory, drops `-include-pch`, keeps CMake's
`-include <cmake_pch.hxx>` and prints `parsed N precompiled header(s) from
source`. The preprocessed input is unchanged; the analysis no longer depends on
the compiler that built the tree (ADR 0041, D6).

**The baseline is counted and shrink-only.** `cmake/tidy-baseline.tsv` has one
row per `(path, check)`:

```
# path	check	count	deadline	reason
include/nexigen/app/detail/telemetry_core_impl.hpp	bugprone-unchecked-optional-access	7	2027-03-31	bugprone-review; ADR 0041
```

`count` is the number of distinct `(path, line, check)` sites in that file, a
header finding reported by many TUs counting once. The gate fails on a finding
beyond the accepted count (new finding), on fewer findings than accepted (stale
row), on a row with no finding at all (delete the row) and on an expired
deadline. A line shift therefore changes nothing; only a change in the finding
count does. The reason is the check family (`analyzer`, `bugprone`,
`performance`, `security`, `other`) plus the review rule and ADR 0041.
After `quick-hygiene-closeout` the baseline was **143 rows / 450 findings** (was
164 rows / 480 findings): the five correctness/performance families
(`bugprone-use-after-move`, `bugprone-suspicious-stringview-data-usage`,
`bugprone-integer-division`, `performance-move-const-arg`,
`bugprone-suspicious-memory-comparison`) were fixed without suppressions (all
70 findings removed). The refresh also reconciled pre-existing renamed split
files in the baseline, hence the honest residual was 143/450 rather than
133/410.

After `tidy-critical-burndown` the baseline was **79 baseline rows / 244 findings**
(143/450 → 79/244), and ADR 0133 retired the two `tests/hub` rows to **77 rows /
241 findings**: the 62 selected rows / 203 findings in five families were
fixed without suppressions — production `bugprone-unchecked-optional-access`
(22 rows / 68 findings), production
`bugprone-implicit-widening-of-multiplication-result` (6/6),
`clang-analyzer-optin.core.EnumCastOutOfRange` (24/66),
`clang-analyzer-cplusplus.NewDeleteLeaks` (5/45) and
`clang-analyzer-unix.StdCLibraryFunctions` (5/18). The return-value guards also
cleared one incidental unselected row (`tests/core/core_test.cpp`
`clang-analyzer-core.NonNullParamChecker`, 2 findings), and nine post-baseline
findings already present on the clean tree before the change were reconciled
without adding new rows, so the regenerated baseline is shrink-only. The
unselected residual is **77 rows / 241 findings**; the deadline
(`2027-03-31`), analyzer pin, checks, scope and ADR 0041 policy are unchanged.
ADR 0143 remapped the phmd/recd `main.cpp` rows to the extracted private files
after the tool-monolith split: 4 rows / 36 findings became 6 rows / 32 findings
(`bugprone-unchecked-optional-access` 34 → 30, `performance-enum-size` 2 → 2,
no new check row), so the baseline became 79 baseline rows / 237 findings. ADR 0144
split `phmd_supervision.cpp` and remapped its 4
`bugprone-unchecked-optional-access` findings: 3 move to `phmd_recovery.cpp`
and the single `phmd_claims.cpp` finding is eliminated by an equivalent
optional-sample binding, leaving the baseline at 79 baseline rows / 236
findings (`bugprone-unchecked-optional-access` 170 → 169, no new check row).
ADR 0145 split the remaining eight tool units and remapped the former logd
and sm entry-unit rows: the logd finding moves to `logd_storage.cpp` (1), the sm `bugprone-unchecked-optional-access` row maps
to `sm_runtime.cpp` (9; the optional-sample checks in `sm_channels.cpp` and
`sm_transitions.cpp` are eliminated by behavior-equivalent guards) and the
`performance-enum-size` row maps to `sm_options.cpp` (1), leaving the current
baseline at **79 baseline rows / 230 findings** (`bugprone-unchecked-optional-access`
169 → 164, `performance-enum-size` 14 → 13, no new check row).

Two deviations from the original change plan are accepted and recorded here:
the projected **81 rows / 247 findings** and 60-file scope became **79 baseline rows /
244 findings** and **63 source/test/CMake files** (later 77/241 after hub retirement) because the incidental
`NonNullParamChecker` row and nine pre-baseline findings were cleared and the
fix required `tests/app/app_test_support.hpp` (test-factory ownership),
`tests/com/com_failures_test.cpp` (test optional guard) and
`tests/CMakeLists.txt` (`nexigen_phm` link for `suite_control_test`). The
`EnumCastOutOfRange` test fixes use `std::bit_cast` from the enum's underlying
integer type as the accepted underlying-integer path for out-of-range
rendering/validation assertions; no out-of-range `static_cast` to an enum
remains.

Regeneration is explicit and prints what it wrote:

```sh
python3 cmake/check_tidy.py --build-dir build-tidy --scope all \
    --clang-tidy .venv-tidy/bin/clang-tidy --write-baseline
```

The gate's own rules are tested without a compiler or build tree:
`cmake/check_tidy.py --self-test` covers the toolchain, grammar, matching,
families, PCH and write paths, and `tests/quality/tidy_gate_test.py` drives the
whole gate with a stub analyzer. Both run in CTest, and the tidy job and
`scripts/validate.sh --tier tidy` run the self-test before the real analysis.

Prerequisites: `clang++`, the pinned `clang-tidy` (or a matching package whose
`--version` equals the pin), `cargo`.

### Build budget

```sh
python3 cmake/check_build_budget.py --root .
python3 cmake/measure_build_budget.py --build-dir build-tidy --samples 5 --warmup 1
```

The incremental measurement discards `--warmup` compiles (default one) per
available fixed sample translation unit, then runs the `--samples` measured
rounds (default five) in rotated interleaved TU order and reads each
`ExecuteCompiler` duration from Clang's `-ftime-trace`. stdout prints each TU's
sample count, median and `spread_pct`, and only the report-only
`incremental_p95_ms` row (aggregate p95 over all measured durations) is replaced
in the five-column `quality/build-budget.tsv`; every other row, comment and
order stays byte-identical. The current recorded value is **669.3 ms**
(2026-12-22, Clang 21.1.8 `build-tidy`, five present fixed sample TUs, 1
warmup + 5 measured rounds = 30 compiles / 25 measured durations). Per-TU
medians/spreads in the committed run: `exec/control/execution_dependency`
364.3 ms / 1.0 %, `chrono/adjtimex_status` 651.6 ms / 3.4 %,
`core/log_level_json` 162.2 ms / 3.6 % and
`metrics/metric_daemon_config` (the report-only aggregate p95 remains until
the next calibration run). The fixed sample paths are
`src/exec/control/execution_dependency.cpp`, `src/chrono/adjtimex_status.cpp`,
`src/core/log_level_json.cpp`, `src/metrics/metric_daemon_config.cpp` and
`src/exec/instance/instance_lifecycle.cpp` (ADR 0133); all five are present in
`build-tidy`. There is no
gate, ceiling or spread threshold. `cmake/measure_build_budget.py --self-test`
is compiler-free and CTest registers it as
`nexigen_measure_build_budget_selftest`; the compiler-free
`nexigen_measurement_calibration_test`
(`tests/quality/measurement_calibration_test.py`, ADR 0078, ADR 0137) checks
that the five sample paths exist and are unique, and that the header-cost
sample/artifact pair and tracked release-bar report match the current sample.

The compiler-free release-bar calibration guard in the same test loads
`cmake/release_bar.py` by path and validates `quality/release-bar.tsv`: exact
header, canonical twelve gate names in `gates(root, True)` order, three
columns per row, PASS/SKIP-only verdicts and one PASS `header-cost` row whose
well-formed detail reports a sample count equal to the `cmake/header-cost-sample.txt`
row count (48). Fixtures reject the stale 30-header report,
missing/extra/duplicate/reordered gates, malformed rows, FAIL verdicts, wrong
sample counts and malformed details; timing magnitudes, spread thresholds and
elapsed times are never asserted (ADR 0137).

`quality/build-budget.tsv` is the authority for the current build-budget rows:
five enforced shrink-only rows (`public_headers`, `header_ratio`,
`json_reach_share`, `json_direct_carriers`, `header_closure_over_50`) plus the
report-only `incremental_p95_ms` row. The gate prints the current measured
values and compares them with the recorded ceiling: a value above the ceiling
fails now, and a value below it fails until the ceiling is lowered in the same
change; a row with a target date fails after that date while missing its target.
Current recorded measurements are `public_headers` 480 (480 public + 54 detail =
534 total), `header_ratio` ceiling 0.8617594254937163 (reported as 0.8618;
480 headers / 557 `.cpp`),
`json_reach_share` 1.5 % (7 / 480) with 1.5 % target,
`json_direct_carriers` 6 with 6 target, and `header_closure_over_50` 0 with
ceiling 0 and target 0, no date (ADR 0079, ADR 0082, ADR 0086, ADR 0098,
ADR 0112, ADR 0122, ADR 0123, ADR 0124, ADR 0126, ADR 0130, ADR 0131,
ADR 0132, ADR 0133, ADR 0136, ADR 0143, ADR 0144, ADR 0145).

- **Fan-in** (not a row): a public header under `include/nexigen/` may be included
  by at most 150 maintained files. `quality/foundational-headers.txt` exempts at
  most eight ubiquitous headers, each with a written reason (`core/result.hpp` is
  the only entry). Adding an exemption requires review and a reason; the cap is
  part of the gate.
- **`public_headers`**: installed public headers, non-`detail/`. Today 480.
- **`header_ratio`**: public non-`detail/`, non-shim headers divided by `src/` +
  `tools/` translation units. It is a **reference** metric with no dated target:
  reuse work raises it while improving the tree, and an empty `.cpp` lowers it
  without changing the code. The ceiling still catches a sudden surface jump.
  Current ceiling 0.8617594254937163 (reported as 0.8618), measured 0.8618
  (480 headers / 557 cpp);
  history and governance are in ADR 0049, ADR 0082, ADR 0086, ADR 0098,
  ADR 0112, ADR 0122, ADR 0123, ADR 0124, ADR 0126, ADR 0130, ADR 0131,
  ADR 0133, ADR 0143, ADR 0144, ADR 0145 and
  [`docs/adr/README.md`](../adr/README.md).
- **`json_reach_share`**: the percentage of public non-`detail/`, non-shim
  headers whose transitive project-include closure reaches the full
  `nlohmann/json.hpp` parser. Reaching only `nlohmann/json_fwd.hpp` does not
  count; the forward declaration is cheap. Today 1.5 % (7 / 480), with the
  1.5 % target and no target date (ADR 0032, ADR 0050, ADR 0053, ADR 0059,
  ADR 0065, ADR 0086, ADR 0098, ADR 0122, ADR 0133); the shrink-only 1.5 % ceiling enforces it. The 7 reachable public
  headers are the six direct carriers plus `core/integrity/verified_file.hpp`
  through `core/settings_io.hpp` and are the recorded floor.
- **`json_direct_carriers`**: the count of public non-`detail/`, non-shim
  headers that include `nlohmann/json.hpp` directly. It drops one per converted
  header. Today 6; the 6 target — the intentional non-convertible floor
  (`chrono/composite_sink.hpp`, `core/{enum_traits,json_field,settings_io}.hpp`,
  `exec/instance/instance_file_io.hpp` and `runtime/thread_management_json.hpp`) — is met
  exactly, so the row carries no date (ADR 0032, ADR 0035, ADR 0059, ADR 0122).
- **`header_closure_over_50`**: the count of public headers whose project-include
  closure contains more than 50 headers. Today 0 (ceiling 0, target 0, no date;
  ADR 0065, ADR 0075, ADR 0079, ADR 0132). No public header exceeds 50; the two
  former offenders `app/application_events.hpp` and
  `logging/com_logger.hpp` are registered at 49 each (budget 49), and the
  CAN bridge closures are 36 each (budget 43).

The TSV has five tab-separated columns:
`# metric<TAB>value<TAB>target<TAB>target_date<TAB>adr` (ADR 0049). `adr` is
`-` or a `docs/adr/` file name; a non-`-` value must name an existing record
that mentions the metric. `check_build_budget.py` compares every enforced row
with the committed baseline loaded from `HEAD` by default (`--git-ref REF` or
`--baseline PATH` selects another ref or file): raising a ceiling or target, or
removing or extending a target date, fails unless the row names a valid ADR;
a value increase for an enforced metric additionally requires that ADR to
contain the new value as a number-bounded token (ADR 0098), while lowering a
ceiling remains shrink-only and needs no ADR. A legacy
four-column baseline is accepted with an implicit `adr="-"`, and an absent
baseline is treated as empty. The report-only `incremental_p95_ms` row is
excluded from relaxation checks. All rows are computed from the include graph
without a compiler. `cmake/header_graph.py` is the single closure walk, shared
with the JSON-free and header-closure gates. The out-of-line program's
per-module table and keep list come from `cmake/audit_json_carriers.py`
(ADR 0032, ADR 0033); the incremental compile p95 is measured with Clang
`-ftime-trace` over a fixed translation-unit sample and written to the same
file. It is report-only. The decision record is ADR 0030; the baseline/ADR
governance is ADR 0049 and ADR 0098.

The opt-in MCAP storage-benchmark adapter (`benchmarks/recorder/CMakeLists.txt`)
is the sole exception that re-enables `-fexceptions` after `nexigen_options`:
`mcap_bench_exceptions` is an isolated interface target linked after
`nexigen_options` on the benchmark target only. MCAP's writer contains an
explicit `throw`, so a regression that puts `-fno-exceptions` last fails the
MCAP compile itself; production targets never link or inherit this exception
(ADR 0048).

### Sampled header cost

```sh
python3 cmake/measure_header_cost.py --build-dir build-release-com --output quality/header-cost.tsv
python3 cmake/measure_header_cost.py --build-dir build-release-com --runs 5 --warmup 1
python3 cmake/measure_header_cost.py --self-test
```

`cmake/header-cost-sample.txt` names 48 headers: the most-included public
header of each module plus the recorded heavy headers (including the metrics
meter/provider, telemetry-core and synchro declaration samples, parser-free and
definitions-support samples from ADR 0050, ADR 0053, ADR 0059, ADR 0062,
ADR 0065 and ADR 0079). The tool validates every sampled header, then compiles
each one standalone (`-fsyntax-only`) with the project's semantic front-end
flags of the widest project translation unit in the build's compilation
database: `--warmup` discarded warmup compiles per header (default one)
followed by `--runs` measured rounds (default three) in rotated, interleaved
header order. It records median, p95, maximum, `runs` and
`spread_pct = 100 * (max - min) / median` (0.0 when median ≤ 0) per header with
the compiler, flags and date. `quality/header-cost.tsv` starts with
`# protocol	measure-header-cost-v1	warmup=<n>	rounds=<runs>` and a nine-column
header (`header`, `median_ms`, `p95_ms`, `max_ms`, `compiler`, `flags`, `date`,
`runs`, `spread_pct`); the old seven columns keep their names/order/format and
all `#` lines are skipped by parsers. Deterministic graph metrics decide,
timing is corroborating evidence only. Optimizer, LTO and codegen flags are
dropped: the sample measures the front-end parse cost.

This is **not** a pre-commit gate, because runners vary by more than the
improvements we chase. The release bar's `header-cost` row runs the measurement
into a temporary file (default `--runs 3 --warmup 1`: 48 warmup + 144 measured =
192 compiles), parses the nine-column rows, fails when the tool fails, a row is
malformed or a sample's maximum exceeds the 5 000 ms hard bound, and reports the
sample median, p95 and worst `spread_pct` with its header. It does not compare
against recorded numbers or gate on spread. A runner without a configured
`build-release-com` reports the row as SKIP. The committed `--runs 5` evidence
run (2027-01-01, ADR 0060, ADR 0078, ADR 0079, ADR 0132, ADR 0133, ADR 0136, ADR 0137) covered 48 headers
(protocol v1, 288 compiles): max median **3 178.0 ms** (`synchro/detail/sync_generator_impl.hpp`), max p95/max
**3 321.6 ms** (`synchro/detail/sync_consumer_impl.hpp`), spread range
3.3 %–20.9 %, worst spread **20.9 %** (`hw/can/com/can_transmitter.hpp`; exceeds the 15 %
decision-process bound, so timing is corroborating only and deterministic
graph metrics decide). Every row stays below the 5 000 ms hard bound. The
tracked `quality/release-bar.tsv` report was refreshed on 2027-01-01 with
`python3 cmake/release_bar.py --root . --skip-heavy` against a configured
`build-release-com` tree (ADR 0137): the header plus the twelve canonical
gates in order, 8 PASS / 0 FAIL / 4 SKIP (coverage, fuzzing, mutation and
latency are absent nightly/heavy artifacts) and a live `header-cost PASS 48
header(s): median 477 ms, p95 3039 ms, worst spread 16.5% on
logging/log_daemon_config.hpp (135.6s)` row. Runner timing values are point-in-time
evidence, not thresholds. The compiler-free
`nexigen_measurement_calibration_test` (ADR 0078, ADR 0137) checks
`cmake/header-cost-sample.txt` against the artifact rows, header existence,
protocol, nine columns, run counts, timings and dates, and validates
`quality/release-bar.tsv` for its exact header, canonical twelve-gate order
from `release_bar.py::gates(root, True)`, three-column rows, PASS/SKIP-only
verdicts and one PASS `header-cost` row whose reported sample count matches
the 48-row sample; fixtures reject the stale 30-header report,
missing/extra/duplicate/reordered gates, malformed rows, FAIL verdicts, wrong
sample counts and malformed details without asserting timing magnitudes,
spread thresholds or elapsed times. The previous baseline runs and their
drift are recorded in ADR 0060, ADR 0078, ADR 0079 and ADR 0137.

**Decision rule (ADR 0060).** Deterministic include-graph metrics
(`check_build_budget.py`, JSON-free and closure gates) decide compile-surface
budget/floor/closure changes; sampled header cost and the report-only
incremental p95 are corroborating evidence only. Before/after timing must use
the warmup/interleaved protocol in the same session on a quiet host; if an
unchanged control header drifts by more than **15 %** median (or a run reports
an unstable spread), the timing result is inconclusive and re-run, and must not
be cited as evidence for a budget change. The 15 % bound is a decision-process
rule, not a release-bar failure threshold. `cmake/measure_header_cost.py
--self-test` is compiler-free and CTest registers it as
`nexigen_measure_header_cost_selftest`.

### Latency budget and regression

```sh
cmake -S . -B build/latency -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DNEXIGEN_BUILD_LATENCY_BENCHMARKS=ON \
  -DNEXIGEN_ENABLE_COM=ON
cmake --build build/latency --target nexigen-latency --parallel 2
scripts/run-latency.sh build/latency
python3 cmake/check_latency.py --root .
python3 cmake/check_latency.py --root . --report
python3 cmake/check_latency.py --root . --budget --history quality/latency-history.tsv
python3 cmake/check_latency.py --root . --self-test
```

`benchmarks/latency/` builds only with `NEXIGEN_BUILD_LATENCY_BENCHMARKS=ON` and
measures five scenarios on `CLOCK_MONOTONIC_RAW` with the measuring thread pinned
by `sched_setaffinity`: `supervisor_tick`, `com_publish_receive`,
`logging_emit_drain`, `recorder_capture_pwrite` and `waitset_try_wait_drain`.
The `recorder_capture_pwrite` label follows P3-40; the shipped `SessionWriter`
segment write is `write(2)`, so the row measures the real capture → segment-write
path. `waitset_try_wait_drain` similarly follows the roadmap label and measures
`EventListener::try_wait`; `com::WaitSet` has no `try_wait`.
Each repeat is 25 % warmup plus 10 000 samples, five repeats per scenario, and the
reported p50/p99/p99.9/max is the median of the repeats.

`scripts/run-latency.sh` writes `quality/latency.tsv` atomically (temporary file
then rename). The file is a nightly artifact, is never committed and is not part
of a pull-request build. `cmake/check_latency.py` enforces the header, one row
per scenario, non-negative integers, samples ≥ 10 000, repeats ≥ 5 and a
`last_run` no older than seven days; a differing `method` between rows warns
that the series is not directly comparable. `--report` prints the p99.9 per
scenario and the host. `--self-test` covers every rule, and
`tests/quality/latency_gate_test.py` exercises the same cases against a temp
artifact. `benchmarks/latency/tests/latency_binary_test.py` covers the
refused-pin, COM-missing and delay-injection paths at the binary level; it is
registered as a CTest entry when the benchmark option and tests are enabled. A
COM build runs the five scenarios, asserts the six-line artifact, and reruns
with `NEXIGEN_LATENCY_INJECT_NS=431` to assert the budget gate fails naming
`supervisor_tick`/budget/measured and passes when the supervisor budget is
loosened; a COM-free build asserts exit 2, the missing-option message and no
partial artifact. The
`nexigen_latency_isolation_test` CTest configures a temporary default tree and
an opt-in tree and asserts that only the latter has `nexigen-latency` and that
the `nexigen_exec` sources and compile definitions are identical, so the
“default build excludes” and “no production instrumentation” scenarios are
mechanical rather than manual.

`cmake/check_latency.py --budget` enforces `quality/latency-budget.tsv`
(`scenario<TAB>metric<TAB>budget_ns<TAB>slack_pct<TAB>target_date<TAB>adr`, one
row per metric: `latency.p999` for all five scenarios plus `jitter.p999` for
`supervisor_tick`). The absolute rule fails when a measured p99.9 exceeds
`budget_ns`; the regression rule reads the non-committed
`quality/latency-history.tsv`
(`# last_run<TAB>method<TAB>scenario<TAB>p99_9_ns<TAB>host<TAB>cpu`, one row per
scenario per run, newest last) and fails only when the current five-run median
(four prior runs plus the current run) exceeds the previous five-run median by
both >15 % and >2σ of those five runs; one bound alone reports the movement and
passes. Nine prior runs and a matching `method` are required (a missing/short
history or a method change fails asking for a complete history or a fresh
baseline). A `slack_pct` increase against the committed budget file (`--baseline`
or `git show HEAD:quality/latency-budget.tsv`) or an expired `target_date`
requires a row ADR naming the `latency` gate; a missing budget file fails. The
delay-injection hook `NEXIGEN_LATENCY_INJECT_NS` lives only in the benchmark
`supervisor_tick` harness and makes the gate fail at the baseline p99.9 when the
budget is not loosened. The decision record is ADR 0039.

The release bar's `latency` row runs the budget gate: `FAIL` on a budget or
regression breach or a missing budget/history file, `PASS` otherwise, and `SKIP`
only when the current `quality/latency.tsv` artifact is absent (`--strict`
turns that skip into a failure). The report-only checker path (without
`--budget`) remains available for schema/freshness and `--report`.

The schedule-only `latency-nightly` job in `.github/workflows/ci.yml` runs on
`[self-hosted, linux, nexigen-cgroup]`, configures with the benchmark switch and
COM enabled, runs the five scenarios, enforces the artifact schema/freshness,
restores/appends/saves/uploads `quality/latency-history.tsv` from the Actions
cache even on failure, and then runs
`check_latency.py --root . --budget --history quality/latency-history.tsv`. It is
never triggered by a pull request.

### Supply chain

```sh
scripts/run-release-artifacts.sh
scripts/run-abi-check.sh <previous-tag> HEAD
python3 cmake/check_supply_chain.py --root . --require-osv --require-abi
```

`cmake/gen_sbom.py` reads the `FetchContent_Declare` pins and emits a
CycloneDX 1.5 document (`quality/sbom.cdx.json`) with every vendored dependency
(name, tag or commit, hash/reference) plus the probed system packages.
`scripts/run-release-artifacts.sh` runs `osv-scanner` over it when the tool is
installed. `scripts/run-abi-check.sh` builds two revisions with
`BUILD_SHARED_LIBS=ON` and compares every `libnexigen_*.so` with `abidiff`; a
removed/changed symbol is written to `quality/abi-report.txt` and fails.

The gate fails on a missing pinned component, a high/critical OSV finding, or a
removed symbol; a missing OSV/ABI report is `SKIP` locally and `FAIL` in the
nightly/tag jobs (`--require-osv` / `--require-abi`). Prerequisites:
`osv-scanner`, `abigail-tools` (`abidiff`), `clang`/`gcc`, `cmake`, `ninja`.

### Mutation testing

```sh
scripts/run-mutation.sh build/mutation
python3 cmake/check_mutation.py --root .
```

Configures a Clang build with Mull's compiler plugin
(`-fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line`), builds
`nexigen_core_tests`, `nexigen_chrono_tests` and `nexigen_com_tests`, and runs
`mull-runner` on each. The script writes `quality/mutation.tsv` and the top
survivors to `quality/mutation-survivors.tsv`; the gate compares the score with
the `mutation.score` rows in `quality/ratchet.tsv` and fails a report older than
seven days.

The score is honest about what it measures (change
`honest-mutation-measurement`, D1-D4):

- **Product-only denominator.** Mutants in `tests/` are the instrument, not the
  subject, and are excluded from both the count and the score.
- **Single ownership.** A mutant belongs to the module whose
  `include/nexigen/<module>/` or `src/<module>/` directory contains it.
  Everything else is *borrowed*: counted in the `borrowed` column for
  visibility, never in `mutants` or `score`. A shared `core` header therefore
  cannot be scored three times.
- **Repeated, serialized runs.** Each module runs twice
  (`MUTATION_RUNS=2`) with one Mull worker (`MUTATION_WORKERS=1`). A mutant is
  killed only when every run kills it, a timeout only when every run times out,
  and any mixed result survives.
- **Strict, not effective.** `score` is `killed / mutants`; a timeout is
  **not** a kill. The `effective` score `(killed + timeout) / mutants` is a
  diagnostic only and never the floor. To stop a module gaming strict by
  hanging everywhere, a module whose timeouts exceed **15%** of its mutants
  fails the gate even when strict passes.

`quality/mutation.tsv` has eight columns:

```text
# module	mutants	killed	survived	timeout	score	borrowed	last_run
core	159	144	11	4	90.6	179	2026-12-21T06:43:35Z
```

`mutants` is `killed + survived + timeout`; `score` is the strict score.
`check_mutation.py` rejects an arithmetically inconsistent row, a strict score
below the floor, a timeout share above 15%, and a report older than seven days.

Recompute the reported rows from reports already on disk without rerunning
Mull (the report mtime becomes `last_run`):

```sh
scripts/run-mutation.sh --rescore build/mutation
```

The accounting is self-tested before it sees a real run:

```sh
python3 cmake/mutation_score.py --self-test
python3 cmake/check_mutation.py --self-test
```

Mull's cache key can reuse stale results across test-suite changes, and running
several mutant binaries at once makes the timing-sensitive suites flap. The
nightly invocation therefore disables the cache and serializes execution:

```sh
MUTATION_RUNS=2 MUTATION_WORKERS=1 MUTATION_NO_CACHE=1 \
    scripts/run-mutation.sh build/mutation
```

Serialized measurement is the honest baseline. The parallel `com` run used to
report 100.0% because the test process failed under contention for every
mutant; the serialized pre-test baseline was 50.0%. Current measurement (serialized no-cache two-run protocol, ADR 0070):
strict scores `core 144/159 = 90.6 / chrono 259/304 = 85.2 / com 263/304 =
86.5`, timeout shares `2.5 % / 0.3 % / 0.3 %`; the three `mutation.score`
ratchet floors are `core 90.0 / chrono 80.0 / com 80.0`. Residual equivalent,
unreachable and hard-to-inject survivors remain in
`quality/mutation-survivors.tsv` and ADR 0070; history is in
[`docs/adr/README.md`](../adr/README.md). A module that falls below its
floor still needs either targeted tests or a documented floor re-baseline.

Prerequisites: `mull-18` (Cloudsmith repository, LLVM 18 plugin), `clang`,
`cargo` (the `com` target links iceoryx2). The CI `mutation-nightly` job installs
Mull and runs the same commands. Trimming a module from the job requires an ADR
that names the module and the reason; silently dropping one fails the
`mutation.score` coverage of the ratchet.

### Static analyzer

```sh
python3 cmake/check_fanalyzer.py --build-dir build-cov-com-honest --jobs 16
```

Re-compiles every `src/` translation unit from the compilation database with
GCC `-fanalyzer -fsyntax-only` and fails on any `[-Wanalyzer-*]` diagnostic.
Accepted findings live in `cmake/analyzer-baseline.tsv`
(`path<TAB>line<TAB>check<TAB>deadline<TAB>reason`); an entry whose deadline has
passed fails the gate. The nightly `analyzer-nightly` job configures a COM build,
builds the generated transport headers, and runs this script.

### Viewers

See the viewer tier above: it needs `cargo` because the viewers link
`nexigen::com`, but no display.

## Bypass

```sh
SKIP_QUALITY_GATES=1 git commit ...
```

This skips both stages. The pre-push hook still runs the whole-tree gates, so an
emergency commit cannot be pushed without the checks unless the variable is set
again.

## The ratchet

`quality/ratchet.tsv` is the only place a quality threshold lives. CMake, CI and
this page read it; none of them repeats a number. The format is strict TSV:

```
# gate	scope	floor	target	target_date	adr
coverage.total	-	<floor>	<target>	<target_date>	-
coverage.module	exec	<floor>	<target>	<target_date>	<adr or ->
coverage.module.com	app	<floor>	<target>	<target_date>	<adr or ->
```

A `coverage.module.com` row is the COM-build floor for that module and applies
only when `NEXIGEN_ENABLE_COM=ON`; the plain `coverage.module` row stays the
non-COM floor. The two builds compile different source sets for a few modules —
the COM build adds the iceoryx2 policies and transport paths — so one number
cannot be honest for both. The COM row never replaces or lowers the non-COM
row, and every covered module still needs a plain row, so the gate cannot pass
a module by omission.

Rules enforced by `cmake/check_ratchet.py` (in the pre-commit hook and CI):

- the header and every row are exactly six tab-separated fields, with no inline
  comment and no trailing whitespace, so CMake (`file(STRINGS)`) and Python
  (`csv`/`split`) parse the same bytes;
- `target` must be at least `floor`, and a target above the floor needs a
  `target_date`;
- `floor` and `target` may only rise relative to the revision the gate loads as
  its baseline (default: the file at `HEAD`);
- an `adr` value is `-` or a file under `docs/adr/` whose text mentions the
  gate. A decrease is accepted **only** when its row names that ADR.

The escape hatch is therefore a decision record, never a silent edit:

```sh
# deliberately lower a floor
$EDITOR quality/ratchet.tsv        # set adr to 0009-<decision>.md
$EDITOR docs/adr/0009-<decision>.md  # name the gate and record the measured value
python3 cmake/check_ratchet.py --root .
```

CI never passes a floor: the coverage jobs configure with
`-DNEXIGEN_COVERAGE_RATCHET=<path>` and CMake builds
`NEXIGEN_COVERAGE_MODULE_GATES` from the rows whose scope is built.

### Accepted residual floors

These remainders are accepted floors, not forgotten debt. They were decided in
[ADR 0059](../adr/0059-compile-surface-wave3.md),
[ADR 0062](../adr/0062-compile-surface-wave4.md),
[ADR 0063](../adr/0063-coverage-debt-wave3.md),
[ADR 0065](../adr/0065-compile-surface-wave5.md),
[ADR 0079](../adr/0079-compile-surface-wave6.md),
[ADR 0082](../adr/0082-public-installable-closeout.md) and
[ADR 0086](../adr/0086-public-surface-wave2.md) and
[ADR 0098](../adr/0098-public-surface-wave3.md), with the navigation
map in [`docs/adr/README.md`](../adr/README.md):

- **Public-surface rows (0):** `cmake/public-surface.tsv` is header-only with
  zero data rows after the structural floors were retired. ADR 0130 folded
  `com/event_time_source.hpp` declarations into `com/event/event_header.hpp`,
  `com/event_sequence_tracker.hpp` declarations into
  `com/event/event_consumer.hpp` and moved `synchro/sync_faults.hpp` to
  COM-only `synchro/detail/sync_faults.hpp`. ADR 0131 folded
  `com/error_mapping.hpp` declarations into `com/pubsub/error.hpp`,
  consolidated `core/int128.hpp`/`chrono/domain_map.hpp` into
  `chrono/domain_coefficient.hpp` and promoted named
  `core::json_field`/`core::json_schema` namespaces in existing
  `core/json_field.hpp`; six helper rows were retired by real moves/merges
  without shims (start-report to private `detail/`, fixed-text helpers into
  `logging/logger_core.hpp`, spam protection into `logging/producer.hpp`,
  thread slot into `metrics/sharded_scalar.hpp`, id generation into
  `tracing/span_context.hpp`, seqlock into `chrono/time_base_block.hpp`;
  ADR 0086).
- **Definitions-support headers (12 rows):** 4 `both` and 8 `com_only`
  (`cmake/definitions-support.tsv`; ADR 0051, ADR 0077, ADR 0082, ADR 0090,
  ADR 0130).
- **Namespace exceptions (11 rows):** `cmake/module-namespace-exceptions.tsv`
  (ADR 0075, ADR 0082, ADR 0131, ADR 0136; the former `error.hpp` row is
  retired because `error.hpp` is pure vocabulary and error mappings live
  privately in the backend).
- **JSON reach 1.5 %:** 6 intentional JSON direct carriers across 7 reachable
  public headers (7/480). They are deliberate keepers (ADR 0059, ADR 0065,
  ADR 0086, ADR 0098, ADR 0122).
- **Measured closure floors:** `telemetry_core_impl` 74 (template-bound
  `TracerProvider`/`MetricProvider`/policy sinks),
  `application_impl_definitions` 111, `application_impl_state` 59,
  `application_instruments_definitions` 81, synchro supports 86/74/83 and exec
  supports 17/20 (ADR 0062, ADR 0065, ADR 0077, ADR 0098).
- **Coverage:** 7 files / 14 lines of declared exclusions, and classified
  defensive lines `com` 70 / `app` 48 (ADR 0063).
- **Rule:** revisit only when a new deterministic fault-injection seam or a
  stable measured compile-time win appears. Do not chase 100 % coverage or
  zero closure for their own sake; do not lower floors or widen exclusions.
  Active dated debt stays separate: the tidy baseline (2027-03-31), the
  scenario target 100 % (2027-03-31), and mutation floors below measured
  scores.

## Coverage

```sh
scripts/validate.sh --tier coverage
```

Configures `build-coverage` with `-DNEXIGEN_ENABLE_COVERAGE=ON`, builds it, and
runs the `coverage` target. Every floor comes from `quality/ratchet.tsv`; the
target passes `--require-exclusion`, so a compiled file that produced no gcov
data fails the run unless a row in `cmake/coverage-exclusions.tsv` declares it.

The denominator is the compiled source set, not the set of files gcov happened
to touch: a built file that no test executes scores 0 %. The report prints line
and branch percentages per module (gcov runs with `-b`), and the `coverage.branch`
rows gate branch coverage just like `coverage.module` gates lines. A module with
a declared branch floor but no branch data fails instead of passing silently.
The report prints the declared exclusions with their file/line counts and their
reason. Test-only tool sources — every compiled source or header under `tools/`
whose path has a `tests/` segment or whose basename stem ends in `_test`/`_tests`
— are reported separately as `test-only: N file(s), M line(s)` and excluded
from the scored module and aggregate line/branch ratios; product headers they
exercise still count. Test-only tool tests remain colocated under their tools;
`cmake/coverage-exclusions.tsv` stays at its 7 COM / 2 non-COM product rows and
never lists a test path. `coverage_report.py --self-test` is registered in CTest
as the compiler-free `nexigen_coverage_report_selftest`.

The canonical coverage tiers have report-only wall-time budgets as well
(`coverage` and `coverage-com` rows of `quality/test-cycle-budget.tsv`); the
same `python3 cmake/report_test_cycle.py --root .` report reads
`build-coverage/validate-coverage.log` and
`build-coverage-com/validate-coverage-com.log`, prints `unknown`/`SKIP` when a log
or `Total Test time (real)` line is absent, and warns without failing on any
overrun (ADR 0068). The budgets are planning ceilings, never coverage-floor,
ratchet, release-bar or CI timing assertions.

A non-COM floor is set to the measured value: `coverage_report.py` compares the
displayed tenths with a 0.05 tolerance, which absorbs the one- or two-line drift
gcov shows between identical runs. A `coverage.total` floor raised to its
measured value has no headroom: the COM viewer-enabled tree measures
48 327 / 50 530 = 95.6 % against the 95.2 % floor (recorded floor unchanged by
ADR 0058). Any change that moves the scored line set (a removed source
file, a built TU that gains or loses scored lines, a quarantined test that was
the only coverer of a path) must re-run both coverage tiers before
`quality/ratchet.tsv` is touched. Branch counters move by a whole branch
(0.09–0.5 points), so branch floors keep 0.5–0.7 points of headroom instead.
The COM build scores a different source set, so it reads `coverage.module.com`
rows where they exist: those are set the same way from the COM measurement.
Modules that are compiled only in the COM build (`synchro`) keep their plain
`coverage.module` row; the COM tree is where it is scored, so that run is the
only one that enforces it.

The same gate in the COM tree (the CI `coverage-com` job) is:

```sh
scripts/validate.sh --tier coverage-com --j 64
```

It configures a fresh `build-coverage-com` with `-DNEXIGEN_ENABLE_COM=ON`,
`-DNEXIGEN_ENABLE_COVERAGE=ON`, fault injection and MCAP, all three
`-DNEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}=ON` and all three
`-DNEXIGEN_{CANVIEW,LOGVIEW,VIDEOVIEW}_GUI=OFF`, shares the ratchet through
`-DNEXIGEN_COVERAGE_RATCHET`, and runs the `coverage` target. The tree is
removed first because the report globs every `.gcno` under the build dir: a
tree left by an older generator would leak stale notes into the denominator.
This is the lane that scores `synchro`, the `.com` module overrides and the
`canview`/`logview`/`videoview` buckets. For an offline run, point
`NEXIGEN_ICEORYX2_SOURCE_DIR` at an existing clone; the tier passes it as
`-DFETCHCONTENT_SOURCE_DIR_ICEORYX2` so CMake does not clone `iceoryx2` again.

The aggregate scope is selected from the configuration: COM with all three
headless viewers uses the `coverage.total com-viewers` row (measured floor
95.2, target collapsed to the floor with date `-` by ADR 0058); COM without
viewers keeps `coverage.total com`; non-COM uses `coverage.total -`. Canonical
measurements (2026-12-26, ADR 0058, ADR 0063, ADR 0094, ADR 0108): non-COM
**31 660 / 32 756 = 96.7 %** lines (branch 18 687 / 21 673 = 86.2 %), 55/55
tests, `app` 97.7 %, `hw` 100.0 %, `core` 1 010 / 1 034 = 97.7 % (floor 97.6,
branch 547 / 612 = 89.4 %, floor 89.3), `logging` 97.4 % (floor 97.4),
`metrics` 96.8 % (floor 96.8), `tracing` 95.8 % (floor 95.8), `exec` 96.2 %
(floor 96.2); COM viewer-enabled **67 750 / 71 016 = 95.4 %** (branch 39 112 /
47 020 = 83.2 %), 202/202 tests, `app` 97.5 % (floor 97.5), `com` 97.4 %
(floor 97.4, branch 87.9 %), `phm` 97.1 % (floor 97.1), `logging` 97.1 %
(floor 97.1), `metrics` 97.1 % (floor 97.1), `tracing` 97.1 % (floor 97.1),
`sm` 97.7 % (floor 97.7), `canview` 91.0 %, `logview` 91.3 %, `videoview`
92.8 %, `tools` 94.0 %, `tools-hw` 100.0 %, `supervised_entity.hpp` 100.0 %.
Exclusions stay declared at 8 COM-product files / 26 lines and 2 non-COM
files / 3 lines (no test path); the remaining uncovered lines are defensive
OS/transport/error arms and private invariants as recorded by ADR 0063 and
ADR 0108 (no new fault-injection seams, production edits or exclusion-table
rows).
Coverage-floor history is recorded in ADR 0058, ADR 0063, ADR 0094 and
ADR 0108; see [`docs/adr/README.md`](../adr/README.md).
Configuring coverage with only one or two viewers fails with an error naming
all three `NEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}` options, and a missing
`coverage.total` row for the selected scope fails configure instead of leaving
the aggregate gate disabled.

## Viewers tier

```sh
scripts/validate.sh --tier viewers --j 64
```

Configures `build-viewers` with `-DNEXIGEN_ENABLE_COM=ON`, all three
`NEXIGEN_BUILD_*VIEW=ON`, and all three `*_GUI=OFF`, then builds the viewer
binaries and headless test executables and runs every
`nexigen_{canview,logview,videoview}_*` test. It needs the Rust toolchain
(`cargo`) because the viewers link `nexigen::com`; it never opens a window.
The CI `viewers` job runs the same configure/build/test triple as the quick
headless contract check. The canonical COM coverage tier (`coverage-com`, CI
job `coverage-com`) also configures all three headless viewers and scores
`canview`, `logview` and `videoview` as separate buckets under the `com-viewers`
aggregate scope; the fast `viewers` tier does not replace that coverage gate.

## Flakes and quarantine

No gate retries a test. `cmake/check_flake_policy.py` fails the hook when
`CMakeLists.txt` or a workflow reintroduces a `--repeat until-pass` retry.

A test that is observed failing intermittently goes into `cmake/quarantine.tsv`
with four tab-separated fields:

```
# test	owner	deadline	reason
```

The header-only table with zero data rows is valid: CMake writes an empty
`CTEST_CUSTOM_TESTS_IGNORE`, so no test is ignored, and
`cmake/check_flake_policy.py` passes. A row with a test name adds it to the
ignore list; a past deadline fails the gate and names the test and owner. The
nightly `flake-nightly` job configures with
`-DNEXIGEN_RUN_QUARANTINE=ON` (which stops ignoring the entries), runs the
quarantined set plus a fixed suite sample 20 times with
`scripts/run-flake-report.sh`, writes `quality/flake-report.tsv`, and fails when
the measured rate exceeds the `flake.rate` ceiling from `quality/ratchet.tsv`.

Re-admit a quarantined test only after its root cause is fixed and a recorded
loop of 1 000 consecutive clean runs on a quiet host has passed; remove its row
in the same change. The requirement and scenarios live in
`quality/definition-of-done`.

The 2026-12-20 `test-architecture-hygiene` work root-caused both known
timing-sensitive suites without adding retries, quarantine rows or blanket
timeout inflation. The ASan COM `nexigen_synchro_tests` `generator faulted
restart` failure came from arming the clock fault before the first epoch event
was delivered, so some runs had no prior epoch to compare against after
restart; the test now pumps one event through the consumer set before arming
the fault, and runner/integration waits use bounded event-driven conditions
instead of fixed sleeps. The Release COM `nexigen_logging_tests` idle
wake/stop and newer-barrier tests used tight scheduler-dependent bounds and a
50 ms request-record sleep; the idle bound is a generous bounded deadline and
the superseded-barrier test observes the recorded request through a test-only
`NEXIGEN_LOGGING_TESTING` accessor; the strict Release latency benchmark keeps
its pinned measurement placement through the metered/anti-spam and suppression
windows without changing the then-current 20 ns gate (now 25 ns per
ADR 0073). Both suites were then verified by 100
consecutive clean runs in each canonical cell and the full sequential matrix.

## CI

`.github/workflows/ci.yml` runs the same scripts (the `Complexity` job builds
the `complexity-check` target, and the coverage job runs the gated target), so a
green local hook is the same verdict as CI, one round-trip earlier.
The `openspec` job runs `openspec validate --specs --strict` and
`openspec validate --changes --strict`.

### Opt-in real-cgroup job

`nexigen_exec_time_budgets_tests` runs its real-hierarchy check on a delegated
cgroup v2 subtree when one is available and skips otherwise, so the default
container CI stays portable. Dispatch the `real-cgroup` job manually
(`workflow_dispatch` with `real_cgroup: true`) on a runner carrying the
`nexigen-cgroup` label; it sets `NEXIGEN_REQUIRE_REAL_CGROUP=1`, which turns an
unavailable delegation into a test failure instead of a skip.

## Config API

`cmake/check_config_api.py --root . --report` enforces
`quality/config-api.tsv` (`# config_api 3`, columns `module`, `header`,
`type`, `member`, `role`, `adr`) and ADRs 0114/0120/0121: strict
version/header/module/header-ownership/row/role/ADR validation, immutable
`validated-config`/`validated-policy`/`validated-loader` storage/accessor/
setter checks, static factories for configs/policies, qualified nested
`Outer::Builder` public-method extraction (including `Settings::Options::Builder`),
exact builder-method matching, data-driven `MODULE_RULES` for validated/policy/
loader roles, and fail-closed rejection of old `policy-option`/`loader-dto`
member rows, removed raw config types/overloads/`config_error`/raw supervision
resolution/shim declarations/removed headers. Best-effort loaders write only
through module-private `src/<module>/settings_staging.hpp` friend staging and
commit immutable snapshots; callers use module-owned builders/`with_*`/apply
APIs (ADR 0121). Fixture scenarios live in
`tests/quality/config_api_gate_test.py`; both CTests
(`nexigen_config_api_gate`, `nexigen_config_api_gate_selftest`) are registered
in both Python branches of `tests/CMakeLists.txt` and the gate is part of
`cmake/quality_gate_runner.py` as `check_config_api`. Run
`python3 cmake/check_config_api.py --root . --report` before changing any
public construction-config surface; see `docs/agents/config-api.md` and the
module docs (`logging-config-api.md`, `validated-logger-config.md`,
`metrics-config-api.md`, `tracing-config-api.md`, `chrono-config-api.md`,
`com-spool-config-api.md`, `app-settings-validation.md`).
The report includes modules, types, rows, `raw_members=0`, validated configs,
policy/loader type records, builders, builder methods and headers (current
totals: 72 types, 258 rows, 15 validated configs, 7 policy types, 14 loader
records, 36 builders with 222 builder methods and 23 headers).
