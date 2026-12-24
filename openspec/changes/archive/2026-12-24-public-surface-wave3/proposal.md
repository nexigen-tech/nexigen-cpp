# Proposal

## Why

The installed public surface has grown fast across the platform waves and the
ceiling mechanism has stopped acting as a real budget:

- public headers grew 549 → 553 → 563 → **581** (`+32`), and
  `public_headers` ceiling now points to ADR 0092, which justified **553**, not
  563 or 581; `check_build_budget.py` checks only that the ADR mentions the
  metric name, not the new value;
- `header_ratio` worsened 1.363 → **1.377** and `app/detail` closure budgets
  rose to **113 / 61 / 83** after the status/lifecycle headers;
- four module headers are only aliases over canonical `contracts` vocabulary
  (`app/application_phase.hpp`, `app/application_lifecycle_event.hpp`,
  `sm/sm_group_status.hpp`, `sm/sm_status_snapshot.hpp`), duplicating include
  paths for the same value types;
- two public headers have no external consumer beyond their module, its tests
  and the owning tool (`exec/resource/cgroup_accounting.hpp`,
  `exec/suite/suite_telemetry_profile.hpp`) and therefore are
  implementation-support headers, not installed API.

This wave consolidates the surface back to the single canonical path per
shared payload, demotes implementation helpers to `detail/`, lowers the
shrink-only ceilings, and closes the ceiling-raise loophole: an ADR that raises
`public_headers` or `header_ratio` must name the metric **and the new value**.
No production behavior change, no new capability, no floor lowering.

Baseline on clean `HEAD c4ac024d` (after `platform-status-snapshots`, ADR
0097): 19 modules, 637 headers (581 public + 56 detail), 272 `src/` `.cpp`,
20 CLI tools, 206 capabilities, 1 634 requirements, 4 769 scenarios, 96 ADRs,
384 archived changes; `quality/scenario-map.tsv` 1 897 / 4 769 = 39.78 %,
70 ratchet gates + 206 risk floors; `quality/build-budget.tsv` records
`public_headers` 581, `header_ratio` 1.377 and `json_reach_share` 1.7.

## What Changes

- **Remove four alias headers over `contracts`.** Delete
  `include/nexigen/app/application_phase.hpp`,
  `include/nexigen/app/application_lifecycle_event.hpp`,
  `include/nexigen/sm/sm_group_status.hpp` and
  `include/nexigen/sm/sm_status_snapshot.hpp`; update every include to the
  canonical `nexigen/contracts/...` header and remove the files from the
  public `FILE_SET HEADERS` in `src/app/CMakeLists.txt` /
  `src/sm/CMakeLists.txt`. Shared payload vocabulary has one installed path,
  as rule 2.2 requires.
- **Demote two internal-only headers to `detail/`.**
  - move `include/nexigen/exec/resource/cgroup_accounting.hpp` to
    `include/nexigen/exec/detail/cgroup_accounting.hpp` (and its types to the
    module detail namespace as required for `detail/`), update its `.cpp`,
    tests and `src/exec/CMakeLists.txt` PRIVATE sources;
  - move `include/nexigen/exec/suite/suite_telemetry_profile.hpp` to
    `include/nexigen/exec/detail/suite_telemetry_profile.hpp`, update exec
    sources, tests and `tools/nexigen-exec/main.cpp`, and move it to the
    PRIVATE source set;
  - keep `exec/suite/recorder_config.hpp` public because it appears in the
    public `SuiteManifest` contract; keep the `SessionTail` types public
    because they are the observer/tool API.
- **Lower the ceilings and close the ceiling-raise loophole.**
  - `public_headers`: 581 → **575** (`-6`: four aliases removed, two headers
    demoted); `header_ratio`: 1.377 → **1.363** (575 / 422); `headers_total`
    637 → **633**, `headers_detail` 56 → **58**, `source_cpp` unchanged 272;
  - `cmake/check_build_budget.py` requires that an ADR-backed increase of
    `public_headers` or `header_ratio` contains the metric name and the new
    value; update `--self-test` fixtures accordingly;
  - update `quality/build-budget.tsv` ceilings and ADR reference
    `0098-public-surface-wave3.md`, `cmake/public-surface.tsv` if any row is
    stale, and the `at most 581` / `ceiling (581)` wording in
    `quality/public-surface` and `app/compile-surface` specs to **575**
    (closure budgets for `app/detail` are re-measured and lowered if the
    alias removal shrinks them).
- **Add rule 7.8 and record the decision.** Add to
  `docs/agents/architecture-rules.md` (and `AGENTS.md` Architecture pointer):

  > Shared payload vocabulary has one public path in `contracts`; module alias
  > headers over `contracts` are forbidden. Implementation-only helpers live
  > in `detail/`. A raise of the `public_headers` or `header_ratio` ceiling
  > requires an ADR that names the metric and the new value.

  Add ADR **0098** (Accepted, 2026-12-24) recording the surface history,
  demotions, 575/1.363 ceilings, gate change and verification; update
  `docs/agents/quality-gates.md` (it still states 549), `docs/architecture.md`
  and generated facts/overview, `CHANGELOG.md`, and append-only archive
  amendments.
- **No production behavior, hot path, target, threshold or floor lowering:**
  no semantic change to runtime code; no new compiled target; no test removed;
  scenario-map line shifts only, no capability/requirement/scenario delta.

## Capabilities

### New Capabilities

_None._

### Modified Capabilities

- `quality/public-surface`: MODIFIED
  `The installed surface is budgeted and shrink-only` — ceiling-raise ADR must
  name the metric and new value; reviewed surface target 581 → 575
  (requirement/scenario counts unchanged).
- `app/compile-surface`: MODIFIED
  `The application runtime body separates declaration and optional definitions`
  — public header ceiling wording 581 → 575 (and re-measured app/detail
  closure budgets if lower; counts unchanged).

## Impact

- **Performance, latency, memory:** tooling/API-surface consolidation only.
  Zero runtime effect (0 ns, 0 bytes); compile include closure for consumers
  using shared lifecycle/SM types becomes one canonical header; internal exec
  helpers leave the installed tree.
- **API/headers:** 4 alias headers deleted and 2 internal headers moved to
  `detail/`; canonical `contracts/...` includes replace alias paths
  (intentional cleanup, no compatibility shim). `CMakeLists` header file sets
  and internal source includes updated.
- **Tooling/tests:** `cmake/check_build_budget.py` self-test updated for
  value-named ADR raises; `quality/build-budget.tsv`; `cmake/header-closure-budget.tsv`
  if app closure dropped; regenerated `quality/scenario-map.tsv` (line shifts
  only; 1 897 / 4 769 = 39.78 % unchanged, 70 gates + 206 risk floors).
- **Specs/docs/records:** two MODIFIED capability deltas;
  `docs/adr/0098-public-surface-wave3.md` + `docs/adr/README.md`; rule 7.8 in
  `docs/agents/architecture-rules.md` + `AGENTS.md`;
  `docs/agents/quality-gates.md`; `docs/architecture.md`;
  `CHANGELOG.md`; generated facts regions and Russian overview `.doc`;
  append-only `amendment.md` entries.
- **Gates:** `openspec validate public-surface-wave3 --strict`;
  `openspec validate --specs --strict` (206/0);
  `python3 cmake/check_build_budget.py --root .` and `--self-test`;
  `python3 cmake/check_public_surface.py --root .`;
  `python3 cmake/check_layering.py`, `check_detail_privacy.py`,
  `check_link_graph.py`, `check_definitions_support.py`;
  `python3 cmake/check_ratchet.py --root .` and `--self-test`;
  `python3 cmake/gen_scenario_map.py --root . --check`;
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`;
  `scripts/run-quality-gates.sh`; targeted exec/sm/app tests; canonical
  sequential eight-cell `scripts/run-test-matrix.sh -j 64` and both coverage
  tiers with `-j 64`.
- **Expected facts after archive:** modules 19; headers 637 -> **633** (575
  public + 58 detail); `source_cpp` 272; CLI tools 20; capabilities 206;
  requirements 1 634 (unchanged); scenarios 4 769 (unchanged); ADRs 96 ->
  **97**; archived changes 384 -> **385**.
