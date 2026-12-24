# ADR 0098: Public-surface wave 3 — alias removal, detail demotions and value-named ceiling raises

- **Status:** Accepted
- **Date:** 2026-12-24
- **Change:** `public-surface-wave3`
- **Specs:** `app/compile-surface`, `quality/public-surface`
- **Gates:** `openspec validate public-surface-wave3 --strict`,
  `openspec validate --specs --strict`,
  `python3 cmake/check_build_budget.py --root .` and `--self-test`,
  `python3 cmake/check_public_surface.py --root .`,
  `python3 cmake/check_layering.py`, `python3 cmake/check_detail_privacy.py`,
  `python3 cmake/check_link_graph.py`,
  `python3 cmake/check_definitions_support.py`,
  `python3 cmake/check_header_closure.py --root .`,
  `python3 tests/quality/spec_consistency_test.py`,
  `scripts/run-quality-gates.sh`, targeted app/sm/exec tests, both coverage
  tiers and the canonical sequential eight-cell test matrix with `-j 64`
- **Follows:** ADR 0049, ADR 0077, ADR 0086, ADR 0092

## Context

Baseline on clean `HEAD c4ac024d` (after `platform-status-snapshots`, ADR 0097):
19 modules, 637 headers (581 public + 56 detail), 272 `src/` `.cpp`, 20 CLI
tools, 206 capabilities, 1 634 requirements, 4 769 scenarios, 96 ADRs,
384 archived changes; `quality/scenario-map.tsv` 1 897 / 4 769 = 39.78 %
(70 gates and 206 risk floors); `quality/build-budget.tsv` recorded
`public_headers` 581 with ADR 0092, `header_ratio` 1.377 and
`json_reach_share` 1.7.

Public-surface history was 549 → 553 (ADR 0092) → 563 → **581** (+32 across
waves), and the ceiling had stopped acting as a budget:

- `public_headers` 581 pointed to ADR 0092, which justified 553, not 563 or
  581; `check_build_budget.py` only checked that the row ADR mentioned the
  metric name, never the new value, so an old ADR could justify any later
  increase;
- `header_ratio` worsened 1.363 → 1.377, and `app/detail` closure budgets rose
  to 113 / 61 / 83 after the status/lifecycle headers;
- four module headers were aliases over canonical `contracts` vocabulary
  (`app/application_phase.hpp`, `app/application_lifecycle_event.hpp`,
  `sm/sm_group_status.hpp`, `sm/sm_status_snapshot.hpp`), duplicating include
  paths for the same value types contrary to the single-path rule;
- two public headers had no consumer outside `exec`, its tests and the owning
  tool (`exec/resource/cgroup_accounting.hpp`,
  `exec/suite/suite_telemetry_profile.hpp`) and were implementation support,
  not installed API.

## Decision

### D1. Remove the four alias headers over `contracts`

Deleted the four module alias headers and updated every header, `src/`,
`tools/` and test include to the canonical `nexigen/contracts/...` path
(`contracts/application_phase.hpp`, `contracts/application_lifecycle_event.hpp`,
`contracts/sm_group_status.hpp`, `contracts/sm_status_snapshot.hpp`); removed
their entries from `src/app/CMakeLists.txt` and `src/sm/CMakeLists.txt`. The
contracts headers stay public shared payload vocabulary; no compatibility
shim is kept. `contracts/application_phase.hpp` now includes `<format>` so the
canonical installed header compiles standalone in the packaging smoke test.

### D2. Demote two internal-only `exec` headers to `detail/`

- Moved `include/nexigen/exec/resource/cgroup_accounting.hpp` to
  `include/nexigen/exec/detail/cgroup_accounting.hpp` and its types/helpers to
  `nexigen::exec::detail`; updated `src/exec/resource/cgroup_accounting.cpp`,
  the exec tests and `src/exec/CMakeLists.txt` (private source, no longer in
  the public `FILE_SET HEADERS`).
- Moved `include/nexigen/exec/suite/suite_telemetry_profile.hpp` to
  `include/nexigen/exec/detail/suite_telemetry_profile.hpp` in
  `nexigen::exec::detail`; updated `src/exec/suite/*.cpp`
  (`suite_control.cpp`, `suite_launch_plan.cpp`, `suite_supervisor.cpp`,
  `suite_telemetry_paths.cpp`, `suite_telemetry_profile.cpp`),
  `tools/nexigen-exec/main.cpp`, the exec test and `src/exec/CMakeLists.txt`
  (private source).
- Kept `exec/suite/recorder_config.hpp` public because it is part of the
  public `SuiteManifest` contract, kept the `SessionTail*` types public as the
  observer/tool API, and kept
  `logging/concepts/suspendable_logger_concept.hpp` public.

### D3. Lower ceilings, re-measure closures and tighten the raise gate

- Lowered `quality/build-budget.tsv`: `public_headers` 581 → **575**
  (`-6`: four aliases removed, two headers demoted), `header_ratio`
  1.377 → **1.363** (575 / 422), both with ADR `0098-public-surface-wave3.md`;
  re-measured `json_reach_share` 1.7 % (10 / 575), `json_direct_carriers` 8
  and `header_closure_over_50` 2 (unchanged ceilings).
- Re-measured the `app/detail` closure budgets and lowered them in
  `cmake/header-closure-budget.tsv` and both `app/compile-surface` specs:
  `application_impl_definitions.hpp` 113 → **111**,
  `application_impl_state.hpp` 61 → **59**,
  `application_instruments_definitions.hpp` 83 → **81**.
- Modified `cmake/check_build_budget.py::compare_baseline` (using its `root`
  argument) so a value increase for an enforced metric requires the row ADR
  to exist, mention the metric and contain the new value as a number-bounded
  token (`_number(new_value)`); otherwise it fails naming the metric, old/new
  values and the ADR. Extended `--self-test`: a metric-only ADR is rejected
  for a raise, a metric+value ADR is accepted, an embedded number (`1568` for
  `568`) is not accepted, and the existing `0049-budget.md` fixture now names
  its new value.
- Updated `openspec/specs/quality/public-surface/spec.md` (`at most 575`) and
  `openspec/specs/app/compile-surface/spec.md` (`ceiling (575)` and closure
  budgets 59/111/81), matching their authorities; requirement and scenario
  counts stay 1 634 / 4 769.
- Added rule **7.8** to `docs/agents/architecture-rules.md` and its pointer in
  `AGENTS.md` Architecture: shared payload vocabulary has one public path in
  `contracts`, module alias headers over `contracts` are forbidden,
  implementation-only helpers live in `detail/`, and a raise of the
  `public_headers` or `header_ratio` ceiling requires an ADR that names the
  metric and the new value.

### D4. Records and verification

Updated `docs/agents/quality-gates.md`, `docs/architecture.md`,
`docs/project-brief.md`, the project overviews and regenerated
`docs/project-overview-rus.doc`, `CHANGELOG.md`, generated facts regions,
`quality/scenario-map.tsv` (line shifts only) and append-only archive
`amendment.md` entries; added this ADR and its `docs/adr/README.md` row.

## Rejected Alternatives

- **Keep the four aliases for include convenience.** They duplicate the
  installed path for the same payload types, hide the single canonical
  `contracts` path, and keep the public header count and compile closure
  inflated; the repository is pre-release, so no shim is kept.
- **Move all snapshot types to `detail/`.** `SmStatusSnapshot` and
  `SuiteStatusApp` are transport payload types used across module boundaries
  and by the PHM/SM/EM contracts; they belong in `contracts` / public
  surfaces, not `detail/`.
- **Allow a ceiling raise with a metric-only ADR.** That is the loophole this
  wave closes: an old ADR naming the metric could justify any later value. The
  decision record must also contain the new value as a number-bounded token.
- **Delete tests instead of updating includes/namespaces.** The demotions and
  alias removals intentionally change include paths and the internal
  `exec::detail` namespace; tests were updated to keep the same behavior
  coverage and no test was removed.

## Verification

- `openspec validate public-surface-wave3 --strict`,
  `openspec validate --specs --strict` (206/0) and
  `openspec validate --archived --strict` pass; after archive requirements
  stay 1 634, scenarios stay 4 769, ADRs are 97 and archived changes 385.
- Static gates pass: `check_build_budget.py` (`public_headers` 575,
  `header_ratio` 1.363, `json_reach_share` 1.7 %, `json_direct_carriers` 8,
  `header_closure_over_50` 2) and `--self-test`; `check_public_surface.py`
  (575 public headers, 6 listed); `check_layering.py`,
  `check_detail_privacy.py`, `check_link_graph.py`,
  `check_definitions_support.py`, `check_header_closure.py` (app/detail
  111/59/81), `check_ratchet.py` (70 gates + 206 risk floors),
  `gen_scenario_map.py --check` (1 897 / 4 769 = 39.78 %),
  `check_test_size.py`, `check_architecture_docs.py`,
  `check_docs_links.py`, `tests/quality/spec_consistency_test.py` and
  `scripts/run-quality-gates.sh`.
- Targeted app/sm/exec suites, `nexigen_install_surface_test`, packaging
  smoke, both coverage tiers with `-j 64` and the canonical sequential
  eight-cell `scripts/run-test-matrix.sh -j 64` pass with zero failures and
  only existing named skips.
- Final facts after archive: 19 modules, 633 headers (575 public + 58 detail),
  272 `src/` `.cpp`, 20 CLI tools, 206 capabilities, 1 634 requirements,
  4 769 scenarios, 97 ADRs and 385 archived changes.
