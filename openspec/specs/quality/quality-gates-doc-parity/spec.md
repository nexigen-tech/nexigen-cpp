# quality/quality-gates-doc-parity Specification

## Purpose
Keeps the numeric summaries in active quality documentation derived from the
repository authorities, prevents silent prose drift with a fail-closed gate, and
marks or retires superseded audit artifacts.

## Requirements

### Requirement: Numeric summary region is derived from repository authorities

`docs/agents/quality-gates.md` SHALL contain one generated summary region
derived from `quality/ratchet.tsv`, `quality/scenario-map.tsv`,
`quality/traceability-risk.tsv`, `openspec/specs/**/spec.md`,
`cmake/header-closure-budget.tsv` and `cmake/test-size-budget.tsv`, reporting
ratchet/risk rows and tiers, global/module/tier traceability floors and
measured shares, residual, map/heading counts and registry row counts.

#### Scenario: Current summary matches all authorities

- **WHEN** the parity gate runs on the clean tree
- **THEN** the region equals the canonical rendering of `quality/ratchet.tsv`, `quality/scenario-map.tsv`, `quality/traceability-risk.tsv`, scenario headings, `cmake/header-closure-budget.tsv` and `cmake/test-size-budget.tsv`, including the current global bound/total/share/floor/residual, module and tier values, ratchet row count, risk row tier counts, scenario-map row/heading counts, `40` header-closure rows and `0` test-size rows

#### Scenario: Stale global totals, share, floor or residual fail

- **WHEN** the documented global bound, total, share, floor, residual, scenario-map count or heading count differs from the computed value
- **THEN** the gate exits non-zero and reports `docs/agents/quality-gates.md` with line, field, documented value and computed value

#### Scenario: Stale module, tier or registry count fails

- **WHEN** any module or tier floor/measured/target/date, risk-row/tier count, ratchet count, header-closure count or test-size row count differs from its authority
- **THEN** the gate exits non-zero naming the stale field, documented value and computed value, including the `225 -> 242`, `standard 71 -> 88` and `42 -> 40` regression classes

#### Scenario: Missing or malformed authority fails closed

- **WHEN** an authority file is missing, a required TSV header/row is malformed, a listed capability is absent from the specs, or scenario headings are duplicated
- **THEN** the gate exits non-zero naming the authority path and violation instead of rendering or passing silently

### Requirement: Summary region markers and write mode are strict and deterministic

The generated region SHALL use paired
`<!-- quality-gates-summary:begin -->` / `<!-- quality-gates-summary:end -->`
markers with exactly one region. Default check mode SHALL be read-only and fail
closed on missing, duplicate, nested or unbalanced markers; `--write` SHALL
rewrite only region content deterministically, preserve surrounding bytes,
be idempotent and leave the file passing check mode.

#### Scenario: Missing summary marker fails

- **WHEN** the document lacks the begin or end summary marker
- **THEN** the gate exits non-zero naming `docs/agents/quality-gates.md`, the line and the missing marker

#### Scenario: Duplicate, nested or unbalanced markers fail

- **WHEN** the document has two begin markers, nested markers, a stray end marker or an end marker without its begin marker
- **THEN** the gate exits non-zero naming the document, line and marker problem without rewriting the file

#### Scenario: Check mode is read-only on stale documents

- **WHEN** the gate runs in default check mode against a stale summary region
- **THEN** it exits non-zero and the document bytes, mtime and line count remain unchanged

#### Scenario: Write mode rewrites only the region and is idempotent

- **WHEN** `--write` runs on a stale region
- **THEN** only the text between the markers changes, surrounding text stays byte-identical, a following check passes, and a second `--write` makes no change

### Requirement: Numeric summary gate integrates with quality pipelines and fixtures

`cmake/check_quality_gates_docs.py` SHALL run offline with the Python standard
library and be invoked by `cmake/quality_gate_runner.py`
(`scripts/run-quality-gates.sh`), CI static checks and CTest as
`nexigen_quality_gates_docs_gate` plus
`nexigen_quality_gates_docs_gate_selftest` (both Python branches, skip-77).
Its fixture test SHALL cover every scenario and document the gate in
`docs/agents/quality-gates.md`.

#### Scenario: Shared static runner invokes the gate

- **WHEN** `scripts/run-quality-gates.sh` runs on a clean tree
- **THEN** the bounded-parallel manifest executes `cmake/check_quality_gates_docs.py` and reaches a green verdict

#### Scenario: CI and local verdicts agree

- **WHEN** the gate runs locally and in the CI static-check job on the same tree
- **THEN** both use the same command/root and report the same exit code and diagnostics

#### Scenario: CTest registers the gate and fixture selftest

- **WHEN** `tests/CMakeLists.txt` is configured with and without Python
- **THEN** both `nexigen_quality_gates_docs_gate` and `nexigen_quality_gates_docs_gate_selftest` exist with `quality` label, timeout and `SKIP_RETURN_CODE 77` fallback, and the quality-gate runner tests cover the new manifest label

#### Scenario: Fixture scenarios cover success and every failure mode

- **WHEN** `tests/quality/quality_gates_docs_gate_test.py` runs with temporary trees
- **THEN** it proves success, each stale field class, missing/malformed authorities, marker failures, read-only check mode, deterministic/idempotent `--write`, and all 20 `@scenario quality/quality-gates-doc-parity#...` bindings

### Requirement: Stale active prose summaries and historical artifacts are synchronized

`TODO.md`'s parser summary SHALL match `quality/build-budget.tsv` (`6` direct
carriers, `1.4 %` reach, six current carrier paths), and
`docs/agents/quality-gates.md` SHALL state `40` header-closure rows. Historical
wave/audit prose stays frozen; `docs/project-analysis.md` and
`docs/code-analysis-2026-11-03.md` SHALL carry historical-status banners, and
`initial_spec/` SHALL be removed with active references updated.

#### Scenario: TODO parser summary matches the current build budget

- **WHEN** the `TODO.md` parser block is compared with `quality/build-budget.tsv` and ADR 0122
- **THEN** it states `6` direct carriers, `1.4 %` reach (`7 / 500`), lists the six current carrier paths, points to current ceilings, and no open item claims `17` direct carriers or a `10.9 %` floor; historical wave entries stay unchanged

#### Scenario: Quality-gates prose and duplicated active summaries match authorities

- **WHEN** active numeric prose in `docs/agents/quality-gates.md`, `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md` and `docs/project-overview-rus.md` is compared with `quality/ratchet.tsv`, `quality/scenario-map.tsv`, `quality/traceability-risk.tsv` and the gate manifest
- **THEN** stale `2 898 / 5 736`, `50.52 %`, `239` risk floors, `225` rows/`standard 71`, `42 budgeted`, `1 897 / 4 769`, `39.78 %`, `206/206`, `2 872` residual and `27 check_*.py (30 проверок)` claims are replaced by current authorities or a pointer to the canonical summary region, while ADR references remain intact

#### Scenario: Historical analysis snapshots are visibly marked

- **WHEN** the top of `docs/project-analysis.md` and `docs/code-analysis-2026-11-03.md` is inspected
- **THEN** each carries an explicit historical-status banner naming its snapshot date and pointing to current authorities, while its dated body and the existing docs-drift historical allowlist entries remain intact

#### Scenario: initial_spec is removed and active references resolve

- **WHEN** `git ls-files initial_spec` and active documentation are inspected
- **THEN** no tracked `initial_spec/` path remains, active references in `docs/em-deferred.md` and `docs/platform-ideas/suite-platform-orchestration/` describe the removed historical input archive without broken paths, archived changes/ADRs stay frozen, and `check_docs_links.py` passes

### Requirement: Traceability, ADR and final verification record the synchronization

`quality/quality-gates-doc-parity` SHALL bind 20 scenarios at floor `100.0`;
ADR 0125 SHALL record the generated summary region, parity gate and stale-doc
cleanup; scenario map/floors, facts and docs SHALL update without lowering any
existing floor; final static gates, OpenSpec validation, quality tests and the
sequential Debug/Release/TSan/ASan matrix SHALL pass with no production C++ change.

#### Scenario: New capability binds at floor 100 without lowering floors

- **WHEN** `check_traceability.py`, `gen_scenario_map.py --check`, `check_ratchet.py` and `check_architecture_docs.py --show-facts` run after archive closeout
- **THEN** `quality/quality-gates-doc-parity` is bound `20/20` at floor `100.0`, all capabilities meet floors with raised-or-equal scenario floors, and facts update only capabilities `242 -> 243`, requirements `1901 -> 1906`, scenarios `5796 -> 5816`, ADRs `123 -> 124`, archived changes `415 -> 416`

#### Scenario: ADR and documentation record the decision and gate usage

- **WHEN** `docs/adr/0125-quality-gates-doc-parity.md`, `docs/adr/README.md`, `docs/agents/quality-gates.md`, `CHANGELOG.md` and the new capability spec are inspected
- **THEN** they record the generated region markers/fields, `--write`/check semantics, authority inputs, gate integration, historical banners and `initial_spec/` provenance in git history, and list ADR 0125 in the ADR index

#### Scenario: Active summary sweep leaves no known stale numeric claims

- **WHEN** active prose under `docs/` (excluding `docs/adr/`, historical snapshots and `docs/platform-ideas/` dated explorations), `README.md`, `TODO.md`, `GLOSSARY*.md` and `openspec/specs/` is scanned for the audited stale traceability/registry values
- **THEN** no active current-state prose repeats those stale values, and the canonical summary region is the single generated source for the shared traceability/registry numbers

#### Scenario: Final static gates, quality tests and matrix pass

- **WHEN** strict OpenSpec validation, all static quality gates, `check_quality_gates_docs.py`, its fixture test, existing docs/architecture/spec consistency tests, and the canonical eight-cell Debug/Release/TSan/ASan COM/COM-free `scripts/run-test-matrix.sh -j 64` run sequentially
- **THEN** every step/cell passes with zero failures and only existing named skips, no coverage/ratchet floor or budget ceiling is lowered, and `git diff` contains no production C++/header/contract/schema change
