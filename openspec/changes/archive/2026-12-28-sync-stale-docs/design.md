# Design

## Context

See proposal.md — Why. State on clean `HEAD c64bf57e`:

- 19 modules, 553 headers (500 public + 53 `detail/`), 275 `source_cpp`, 23 CLI
  tools, 242 capabilities, 1 901 requirements, 5 796 scenarios, 123 ADRs,
  415 archived changes; 14 platform contracts; 28 JSON schemas;
- `quality/ratchet.tsv`: 70 data rows; traceability global floor `51.34`,
  measured `2 976 / 5 796 = 51.35 %` (residual `2 820`); module floors are
  `app 71.16`, `recorder 67.72`, `hub 40.00`, `tracing 31.47`, `com 77.77`,
  `exec 71.91`, `metrics 42.96`, `logging 55.71`, `chrono 36.23`, `core 10.07`,
  `canopen 50.45`, `hw 45.13`, `synchro 100.00`; tier floors are
  `tier:critical 65.13` (target `100.00`, date `2027-12-31`), `tier:standard
  51.21` and `tier:low 18.43` (measured `65.14 / 51.22 / 18.43`);
- `quality/traceability-risk.tsv`: 242 rows (103 critical, 88 standard,
  51 low); `quality/scenario-map.tsv`: 2 976 data rows, 5 796 unique scenario
  headings; `cmake/header-closure-budget.tsv`: 40 data rows;
  `cmake/test-size-budget.tsv`: `# ceiling 0` with 0 data rows;
- `cmake/quality_gate_runner.py` manifest has 39 entries; `cmake/check_*.py`
  has 45 files (37 manifest entries whose label starts with `check_` plus two
  non-check extras and the field-vocabulary check);
- stale prose found in active docs: `docs/agents/quality-gates.md` lines
  76–78 (`225 rows`, `standard (71)`, `critical (103)`, `low (51)`), lines
  150–164 (old traceability block `2 898 / 5 736 = 50.52 %`, residual
  2 838, `239` risk floors, old module/tier floors), line 1053 (`42` budgeted
  headers); `TODO.md` lines 129–135 (`17` direct carriers, `10.9 %` floor);
  duplicated old traceability paragraphs in `docs/architecture.md` (line 2515,
  plus stale static-depth/coverage snapshots at 2511/2539),
  `docs/project-brief.md` (lines 232–250 plus coverage snapshot),
  `docs/project-overview.md` (lines 244–245) and
  `docs/project-overview-rus.md` (lines 140, 144, 159, 166, 172, 204–212);
- `quality/build-budget.tsv`: `public_headers 500`, `header_ratio
  0.9765625` (500/512), `json_reach_share 1.4` (7/500), `json_direct_carriers
  6`, `header_closure_over_50 2`, `incremental_p95_ms 669.3`; direct JSON
  carriers are `chrono/composite_sink.hpp`, `core/enum_traits.hpp`,
  `core/json_field.hpp`, `core/settings_io.hpp`,
  `exec/instance/instance_file_io.hpp` and
  `runtime/thread_management_json.hpp`;
- `docs/project-analysis.md` and `docs/code-analysis-2026-11-03.md` are
  already listed as `historical` in `cmake/docs-drift-allowlist.txt` but lack a
  visible banner; `initial_spec/` has 38 tracked files (792 KB), referenced by
  active `docs/em-deferred.md` (line 3) and
  `docs/platform-ideas/suite-platform-orchestration/` (`reasoning.md:104`,
  `explorations/01-initial-analysis.md:25`). The archived
  `2026-11-12-track-project-inputs-and-tooling` change committed
  `initial_spec/` as provenance before Git history retention was relied on;
  removal keeps that provenance in Git history and records the commit in ADR
  0125.

## Goals / Non-Goals

**Goals:**

- One generated, machine-checked summary region in
  `docs/agents/quality-gates.md`, derived from the tracked authorities, with
  deterministic `--write` and read-only check mode.
- A new compiler-free parity gate + fixture test integrated into the shared
  static runner, CI and CTest, with fail-closed diagnostics and no build/network
  dependency.
- Active prose summaries synchronized to current authorities (including staled
  duplicates found outside `quality-gates.md`), historical audit docs clearly
  marked, and `initial_spec/` retired with all active references updated.
- New capability `quality/quality-gates-doc-parity` (5 requirements/20
  scenarios), ADR 0125, traceability/risk/map/facts records and final
  sequential verification; no production C++ or contract change.

**Non-Goals:**

- No new C++ code, public header, config type, schema, platform contract,
  telemetry metric, runtime behavior, hot-path change or coverage/ratchet floor
  change.
- No rewrite of dated audit bodies, historical ADRs, archived changes or
  CHANGELOG history; no attempt to parse arbitrary prose or every numeric
  statement in documentation.
- No new dependency (stdlib Python only), no YAML parser requirement, no
  network/git-history access in the gate (except optional verification by
  tasks that removed paths remain recoverable from Git history).
- No change to `quality/build-budget.tsv`, `cmake/header-closure-budget.tsv` or
  `cmake/test-size-budget.tsv` values.

## Decisions

### D1 — A delimited generated summary region in `docs/agents/quality-gates.md`

Replace the hand-written "Current state after archive" paragraph with one
region between exactly one pair of markers:

```
<!-- quality-gates-summary:begin -->
<!-- quality-gates-summary:end -->
```

The region is a deterministic Markdown table (ASCII digits, comma/space
thousands grouping ignored by the parser; canonical renderer emits plain digits
with ` ` grouping matching the surrounding docs style) with these fixed rows,
in this order:

| Key | Source / meaning |
|---|---|
| `ratchet_rows` | non-comment data rows in `quality/ratchet.tsv` (70 currently) |
| `risk_rows` | non-comment rows in `quality/traceability-risk.tsv` (242) |
| `risk_tiers` | `critical=103;standard=88;low=51` |
| `traceability_bound_total` | `bound/total` from `quality/scenario-map.tsv` rows and `openspec/specs/**/spec.md` scenario headings |
| `traceability_share_pct` | measured bound share, 2 decimals (currently `51.35`) |
| `traceability_floor_pct` | `traceability.scenario -` floor from ratchet (`51.34`) |
| `traceability_residual` | `total - bound` (`2 820`) |
| `module_floor_measured` | for the 13 staged module scopes in ratchet order, `scope=floor/measured` pairs, measured rounded like `gen_scenario_map.py` |
| `tier_floor_target_measured` | for `critical`, `standard`, `low`: `tier=floor/target/date/measured` (`-` when no date) |
| `scenario_map_rows` | data rows in `quality/scenario-map.tsv` (`2 976`) |
| `scenario_map_unique_annotations` | unique `(capability, scenario, test, source, line)` rows (`2 976`) |
| `scenario_headings_unique` | count of distinct scenario headings across specs (`5 796`) |
| `header_closure_rows` | data rows in `cmake/header-closure-budget.tsv` (`40`) |
| `test_size_rows` | data rows in `cmake/test-size-budget.tsv` (`0`) |

Values that repeat scenario/ratchet outputs must use the same parsing and
truncation (`(bound * 10000 // total) / 100.0`) and two-decimal formatting
rules as `cmake/gen_scenario_map.py`; the implementation may import/reuse
helpers from that script (or a tiny shared module) to avoid divergent math.
Rationale: parsing hand-written prose is brittle and cannot provide a stable
`--write`; a marker region mirrors the proven `architecture-facts` pattern and
lets authors regenerate after any floor/ratchet update.

Alternative considered: extending `gen_scenario_map.py` to rewrite prose
sentences directly. Rejected because prose wording changes break parsing and
it mixes scenario-map generation with documentation layout.

### D2 — Gate script and diagnostics

Add `cmake/check_quality_gates_docs.py` with the CLI:

```
check_quality_gates_docs.py [--root DIR] [--write] [--self-test]
```

- Inputs are resolved relative to `--root` (default repository root / cwd):
  `docs/agents/quality-gates.md`, `quality/ratchet.tsv`,
  `quality/scenario-map.tsv`, `quality/traceability-risk.tsv`,
  `openspec/specs/**/spec.md`, `cmake/header-closure-budget.tsv`,
  `cmake/test-size-budget.tsv`.
- Default check mode is strictly read-only. It validates authority files/rows
  and scenario-heading uniqueness, checks exactly one begin/end marker pair
  (missing, duplicate, nested, unbalanced all fail with line numbers), parses
  the table keys and compares every value with the canonical render. Diagnostics
  are `docs/agents/quality-gates.md:<line>: <field>: documented <X>, computed
  <Y>` (or authority path for malformed/missing input); exit `0` clean, `1`
  violation, `2` usage/input error.
- `--write` recomputes and replaces only bytes between the markers atomically
  (temp + replace or preserve trailing newline), refuses to create missing
  markers/duplicate markers, is idempotent on a second run, and never runs
  implicitly in check mode. It preserves all surrounding text byte-for-byte.
- Authority parsing is strict: required header, finite rows, no duplicate
  scenario headings, known module/tier scopes; malformed/missing files fail
  closed rather than producing zero values.
- Rationale: same offline/read-only/fail-closed pattern as
  `check_architecture_docs.py`, with no compiler/build tree/PyYAML.

Alternative considered: checking only `quality-gates.md` regex numbers inside
`check_docs_links.py`. Rejected: brittle for prose and does not offer `--write`
or precise field diagnostics.

### D3 — Pipeline integration and tests

- `tests/quality/quality_gates_docs_gate_test.py` builds temporary fixture
  roots (small TSV/spec/doc trees) and covers all 20 scenarios with explicit
  assertions: exact clean render, stale global/module/tier/registry values,
  malformed/missing authorities, duplicate scenario headings, marker failures,
  read-only check (bytes/mtime unchanged), `--write` surrounding-byte
  preservation and idempotence, default root, usage/exit codes and
  self-test/CLI behavior. It carries 20 `# @scenario
  quality/quality-gates-doc-parity#...` annotations matching the capability
  spec and stays under 1 500 lines.
- Register `nexigen_quality_gates_docs_gate` (`check_quality_gates_docs.py
  --root ...`) and `nexigen_quality_gates_docs_gate_selftest`
  (`tests/quality/quality_gates_docs_gate_test.py`) in `tests/CMakeLists.txt`
  in both Python-present and skip-77 branches, label `quality`, timeout `120`.
- Add `check_quality_gates_docs` to `cmake/quality_gate_runner.py`'s
  `GATE_NAMES`/manifest (so `scripts/run-quality-gates.sh`, hooks and
  `scripts/validate.sh` execute it). Add the same command to the CI static
  checks in `.github/workflows/ci.yml` (coverage job's static step block) with
  the same root so local and CI verdicts agree. Update the runner manifest
  fixture expectations if any hardcoded count exists
  (`tests/quality/quality_gate_runner_test.py` iterates the manifest and should
  need no count edit, verify).
- Document the gate in `docs/agents/quality-gates.md`'s "What runs where" table
  and add a short "Numeric quality summary" section naming the region, `--write`
  command, authorities and ADR 0125. Update the `static-depth` mention in
  `docs/architecture.md` and `docs/project-overview-rus.md` to the manifest's
  current entry count after the new gate is added (`40` entries; 46
  `cmake/check_*.py` files if that phrasing is kept, else refer to the
  manifest), rather than the stale `27 check_*.py (30 проверок)`.

### D4 — Synchronize active prose summaries and historical artifacts

- `TODO.md`: rewrite only the open parser summary paragraph to state current
  `quality/build-budget.tsv` values (`6` direct carriers, `1.4 %` reach,
  `7 / 500`, ceilings `6 / 1.4`), list the six actual carriers from ADR 0122
  (`chrono/composite_sink.hpp`, `core/enum_traits.hpp`, `core/json_field.hpp`,
  `core/settings_io.hpp`, `exec/instance/instance_file_io.hpp`,
  `runtime/thread_management_json.hpp`) and mention the reachable
  `core/integrity/verified_file.hpp`; preserve the historical wave 1–4 entries
  and their old numbers as history. Update the reproduce command note to rely
  on `check_build_budget.py` and `audit_json_carriers.py`.
- `docs/agents/quality-gates.md`: replace the old traceability current-state
  paragraph with the generated region (D1); update the risk-registry paragraph
  counts (`242` rows; critical `103`, standard `88`, low `51`) and replace
  duplicated mutable counts there with a pointer where possible; change the
  header-closure sentence `42 budgeted headers` to `40` (matching
  `check_header_closure.py`).
- `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md`: remove/update the stale duplicated
  traceability totals (`1 897 / 4 769 = 39.78 %`, `206/206`, residual `2 872`,
  old tiers/modules) to point at the canonical generated summary region in
  `docs/agents/quality-gates.md` (keep each doc's ADR citations such as ADR
  0124 so existing docs assertions stay green); refresh the static-depth count
  in architecture/overview-rus and the stale `2026-12-26` / `2026-12-23`
  coverage snapshots to current measured values from the latest committed
  logs or point to `quality/ratchet.tsv`/`docs/agents/quality-gates.md`; avoid
  copying the full mutable block into four more places. If
  `docs/project-overview-rus.md` changes, regenerate the paired
  `docs/project-overview-rus.doc` with `scripts/regenerate-rus-docs.py` when
  `soffice` is available (otherwise record the manual release-checklist gap;
  fast gates never invoke LibreOffice per `quality/docs-export`).
- Historical banners: prepend a blockquote banner at the top of
  `docs/project-analysis.md` and `docs/code-analysis-2026-11-03.md` naming the
  snapshot date(s) and pointing to current authorities (`README.md`,
  `docs/architecture.md`, `docs/agents/quality-gates.md`,
  `quality/ratchet.tsv`, `quality/scenario-map.tsv`); leave dated bodies
  unchanged and keep their `historical` allowlist rows.
- `initial_spec/`: delete all 38 tracked files (`git ls-files initial_spec` = 0
  afterwards) and update active references:
  - `docs/em-deferred.md` line 3 — say the 2026-11-10 audit used the historical
    `initial_spec` input archive, removed from the working tree in this change
    (recoverable from git history / ADR 0125), without a broken backticked
    path;
  - `docs/platform-ideas/suite-platform-orchestration/reasoning.md` line 104
    and `docs/platform-ideas/suite-platform-orchestration/explorations/01-initial-analysis.md`
    line 25 — describe the same removed input archive and keep the analysis
    narrative;
  - do not edit archived changes, ADRs (except adding ADR 0125/README), or
    CHANGELOG history even where they mention `initial_spec`;
  - ADR 0125 records the removal and the baseline commit where the archive is
    recoverable; verify `check_docs_links.py` green and no active reference
    resolves to a removed path.

### D5 — Traceability, ADR and verification

- Add ADR 0125 `docs/adr/0125-quality-gates-doc-parity.md` (Accepted,
  2026-12-28) recording the generated summary region, authority set, gate
  behavior, stale-prose sync, historical banners, `initial_spec/` removal and
  rejected alternatives (keep hand-maintained numbers; parse prose; delete
  historical analysis bodies), plus the row in `docs/adr/README.md`.
- Add `quality/traceability-risk.tsv` row
  `quality/quality-gates-doc-parity	standard	100.0	... measured 20/20
  scenarios bound` and `quality/traceability.tsv` row naming
  `nexigen_quality_gates_docs_gate_selftest` (and gate); annotate the 20
  scenarios in the new fixture test. After archive, run
  `gen_scenario_map.py --check`/`--update-floors` (never lower), update
  `quality/scenario-map.tsv` and refresh `expected-facts.tsv` facts: only
  capabilities 242→243, requirements 1901→1906, scenarios 5796→5816, ADRs
  123→124, archived changes 415→416 change.
- Add `openspec/changes/sync-stale-docs/expected-facts.tsv` now (before row
  matches current facts; after row matches post-archive values) because
  `check_architecture_docs.py` requires active changes to carry it.
- Update CHANGELOG with the change summary; no glossary term is introduced.
- Final verification: strict OpenSpec validation for the change, `--specs` and
  archived; full static quality gates (`scripts/run-quality-gates.sh`); new
  gate + fixture test; existing docs/architecture/spec consistency/quality
  runner tests; `scripts/validate.sh --tier ci --j 64`; both coverage tiers
  `-j 64` (unchanged floors); canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; confirm `git diff` has no production
  C++/header/contract/schema edits and no generated logs committed.

## Risks / Trade-offs

- **Generated region adds a new static gate to maintain** → keep it small
  (stdlib, ~200-300 lines), fixture-tested, with `--write`; follow existing
  `check_architecture_docs.py` conventions and fail-closed diagnostics.
- **Prose numbers outside the generated region can drift again** → move the
  canonical traceability/registry numbers into the single region, make other
  active docs point to it instead of duplicating the full block, and add a
  final sweep task for the known stale tokens; avoid promising a prose parser
  for arbitrary sentences.
- **Removing `initial_spec/` drops the working-copy provenance archive** →
  Git history keeps all 38 files at the baseline commit; ADR 0125 records the
  recovery commit and rationale, and active references explain the removal.
  If a contributor needs a document locally, `git show c64bf57e:initial_spec/...`.
- **Overview docs are snapshots by nature** → mark dated snapshots explicitly
  and/or link to current authorities; only replace claims presented as current
  state, not historical ADR/archive prose.
- **Russian `.doc` export may be unavailable without LibreOffice** → fast gates
  never require it; run `scripts/regenerate-rus-docs.py` manually when source
  changes and commit the paired `.doc`, matching `quality/docs-export`.
- **Stale-floor/ratchet updates change numbers during the change** → generate
  the summary region and floors from the same authorities via `--write` and
  `gen_scenario_map.py --update-floors`; never hand-copy values; validate after
  archive.

## Migration Plan

1. Add gate script/fixture test and wire runner/CI/CTest; run gate in check mode
   to see expected current mismatch, then `--write` the summary region and fix
   the other stale prose/banners/removal.
2. Add ADR 0125, CHANGELOG, traceability/risk rows and scenario annotations.
3. Run static gates/tests, archive the change, update scenario map/floors/facts,
   and re-run final validations (including the sequential matrix). Rollback is a
   normal revert of the change commit(s); no runtime/API migration is needed.

## Open Questions

- None; the remaining choices are mechanical (`soffice` availability is a
  release-checklist execution detail, not a design branch).
