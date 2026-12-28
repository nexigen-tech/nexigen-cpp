# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD 8debd2d9`:

- architecture facts: 19 modules, 553 headers (500 public + 53 detail),
  283 `source_cpp`, 23 CLI, 244 capabilities, 1 911 requirements, 5 836
  scenarios, 125 ADRs, 417 archived changes; `quality/ratchet.tsv`: 70 gate
  rows / 244 risk floors; scenario map 3 016 / 5 836 = 51.68 % (critical
  65.14, standard 52.18, low 18.43); 14 platform contracts; 28 JSON schemas
  (24 config), 62 valid / 114 invalid, migration 0; 24 validators / 26
  profiles / 1 normalizer / 9 owners; field coverage 1 141 paths / 2 365 rows
  / 76 probes; generated production headers 390 lines, units 5 426 lines,
  total 5 816, `engine_copies=0`, manifest v3 26 rows; public headers 500/553/53,
  `header_ratio` 0.958 (500/522), JSON reach 1.4 % (7/500), direct 6, closure
  >50 = 2; test-size budget 0 rows/`# ceiling 0`; matrix 182/332 tests per
  cell, all eight PASS, wall sum 1 335 s;
- `cmake/generate_json_schema_contracts.py` is 1 576 lines: lines 49–518
  constants + `compile_schema`/`compile_contracts`, 520–718 C++ helpers +
  test-support renders, 720–1270 production paths/maps/guards/renderers/
  manifests, 1270–1502 drift/check helpers, 1503–1576 CLI/report/summary;
  `check_json_contract_generated.py` and `check_json_schema_enforcement.py`
  import it via `import generate_json_schema_contracts as generator`; tests
  read the generator file directly for token/ceiling assertions;
- `tests/quality/json_schema_compiled_data_test.py` is 789 lines: shared
  constants (`PAIRS`, profile hashes, manifest/report/CLI helpers) at
  lines 1–196 and one `JsonSchemaCompiledDataTest` class with 20 test methods
  (12 generated surface/guards, 8 ownership/behavior/records/final);
- `openspec/changes/archive/` has 417 directories; 86 carry
  `expected-facts.tsv` and 86 carry `amendment.md` (85 older archives were
  amended in the last closeout; the newest archive matched its `after` values).
  `cmake/check_architecture_docs.py` validates each archive via
  `validate_amendment()` requiring per-archive `amendment.md` with `Date:`,
  `Status:`, structured `<fact>: <actual>` lines for every mismatched fact and
  an exact `amendment.md` reference token in `proposal.md`/`design.md`/
  `tasks.md`; `docs/agents/quality-gates.md` documents this and explicitly
  requires successor amendments in the same commit;
- legacy `quality/` registries and check scripts are offline/stdlib-only;
  `check_architecture_docs.py` runs from `scripts/run-quality-gates.sh`, hooks,
  CTest, `scripts/validate.sh` and `--check-change-facts`; its self-test and
  `architecture_docs_gate_test.py` / `architecture_facts_integration_test.py`
  pin amendment diagnostics and fail-closed behavior.

## Goals / Non-Goals

**Goals:**

- Keep `generate_json_schema_contracts.py` as the stable CLI/documentation
  entrypoint while splitting it into four bounded, acyclic private modules
  (`json_contract_model`, `json_contract_compiler`, `json_contract_render`,
  `json_contract_guard`) with facade <=200 lines and helpers <=600 lines,
  preserving byte-identical outputs, guards, reports and public callers.
- Split `tests/quality/json_schema_compiled_data_test.py` into support +
  surface/guard (12 scenarios) + ownership/closeout (8 scenarios) modules each
  <=500 lines with all 20 scenario bindings and assertions preserved.
- Add `quality/archive-fact-corrections.tsv` + `archive_fact_corrections.py`
  + `record_archive_fact_corrections.py` so archived-fact drift can be
  qualified in one append-only ledger row per archive/closeout instead of
  editing every archived `amendment.md`; keep legacy amendments accepted and
  keep malformed/stale/missing corrections fail-closed.
- Add capability `quality/tooling-closeout-efficiency` (5 req/20 scenarios),
  modify architecture-facts specs for ledger alternative, ADR 0127, tests,
  traceability/docs/facts and final sequential verification.

**Non-Goals:**

- No production C++/headers/runtime/schema/profile/contract/generated output
  change; no change to 28 schemas, 62/114 examples, 24/26/1/9 production
  counts, 1 141/2 365/76 coverage, public surface 500/553/53, modules 19, CLI 23
  or `source_cpp` 283.
- No weakening of archive immutability or closed-gate semantics: historical
  `expected-facts.tsv` and existing `amendment.md` files stay byte-identical;
  old archives without expected-facts remain accepted; invalid/missing
  corrections still fail in normal static gate and `--write`.
- No change to test-size/header/build-budget/ratchet floors; no split of
  unrelated large tooling files (`json_schema_engine.py`,
  `json_contract_generated_gate_test.py`, `check_architecture_docs.py`) in this
  change; no new external dependency or network access.

## Decisions

### D1 — Bounded generator modules with a thin CLI facade

Split `cmake/generate_json_schema_contracts.py` by existing seams:

- `cmake/json_contract_model.py` (target <=300 lines): `NO_INDEX`, TYPE/FLAG/
  LITERAL constants, schema-section regex, `production_header_path`,
  `production_unit_path`, `production_namespace`, `production_symbol`,
  `production_owner`, `_config_descriptors`, `production_header_map`,
  `production_output_map`, `production_unit_map`, `production_header_lines`,
  `production_unit_lines`, `production_generated_lines`; owns no rendering or
  file access.
- `cmake/json_contract_compiler.py` (<=600): `_escape_pointer`,
  `_pointer_children`, `_schema_children`, `_collect_nodes`, `LiteralEncoder`,
  `compile_schema`, `_profile_digest`, `compile_contracts`; imports
  `json_schema_engine` and `json_contract_model`; validates all inputs and
  profiles before any output write.
- `cmake/json_contract_render.py` (<=600): `_cpp_string`, `_ident`, `_view`,
  `render_header`, `_literal_kind`, `render_manifest`,
  `render_production_header`, `render_production_unit`,
  `render_production_manifest`, `render_outputs`; imports model only; emits
  byte-identical generated files and deterministic ordering.
- `cmake/json_contract_guard.py` (<=600): production guard token/alias/text,
  ceiling checks, `production_runtime_guard`, manifest/header section drift
  helpers, `_first_differing_field`, `_check_manifest_file`,
  `_check_header_file`, `check_outputs`; imports model; no writing.
- `cmake/generate_json_schema_contracts.py` (<=200): CLI `argparse`
  (`--root`, `--write`, `--check`, `--report`), `run_generate`,
  `_print_report`, `_print_summary`, `main`; imports compiler/render/guard.
  No monolithic state; no circular imports. Update
  `check_json_contract_generated.py` and `check_json_schema_enforcement.py` to
  import the specific modules; update tests that read generator source tokens
  to inspect the owning module (or union of modules) and keep all actual
  generated/report/drift assertions unchanged. Measured per-file line counts
  are recorded in ADR 0127.

### D2 — Split compiled-data tests along scenario seams

Create `tests/quality/json_schema_compiled_data_support.py` (<=500) holding
`ROOT`, `CMAKE`, `CAPABILITY`, manifest/exclusion paths and limits, `PAIRS`,
`ENGINE_TOKENS`, `HEADER_FORBIDDEN`, `BASELINE_PROFILE_SHA`, `read`,
`run_script`, `run_gate`, `assert_gate_fragment`, `manifest_rows`,
`profile_map`, `pair_paths`, `assert_selftest`. Keep
`tests/quality/json_schema_compiled_data_test.py` (<=500) as the surface/guard
suite for scenarios 1–12 (pair declaration/units, declaration-only headers,
tables/definitions, privacy, volume ceilings, oversized header/unit, table/body
in header, engine reintroduction, manifest v3 write, determinism, drift, no
partial writes). Add `tests/quality/json_schema_compiled_data_ownership_test.py`
(<=500) for scenarios 13–20 (existing targets, conformance closure, configure
baselines, coverage exclusions, behavior/profile equivalence, surface/budget,
traceability/facts/docs, final sequential verification). Move each
`@scenario quality/json-schema-compiled-data#...` annotation with its test
method (20 total, each exactly once); no assertion removed/weakened. Register
the new ownership file as `nexigen_json_schema_compiled_data_ownership_test` in
both Python branches of `tests/CMakeLists.txt` (`LABELS "quality"`, timeout
120, `SKIP_RETURN_CODE 77`); keep the existing CTest name for the surface file;
update `quality/traceability.tsv` to list both owners. Measured line counts
recorded in ADR 0127.

### D3 — Central append-only archive-fact corrections ledger

Add `quality/archive-fact-corrections.tsv` (header-only until closeout):

```text
# archive_fact_corrections 1
# archive	date	status	successor	reason	modules	headers_total	headers_public	headers_detail	source_cpp	cli_tools	capabilities	requirements	scenarios	adrs	archived_changes
```

Add `cmake/archive_fact_corrections.py` (<=400 lines, stdlib/offline):

- constants `CORRECTIONS_PATH = "quality/archive-fact-corrections.tsv"`,
  `CORRECTIONS_VERSION_HEADER = "# archive_fact_corrections 1"`,
  `CORRECTIONS_HEADER` with exact 16 columns; fact column order mirrors
  `FACT_ORDER` (11 canonical facts) after metadata;
- `parse_corrections(root, text)` returns rows/errors; strict: exact version
  and column header, 16 tab-separated cells per non-comment row, valid
  `archive` naming an existing `openspec/changes/archive/<date>-<slug>`
  directory containing `expected-facts.tsv`, valid ISO `date`, status
  `accepted` (case-insensitive), non-empty `successor` slug, non-empty
  `reason` without tabs/newlines, and non-negative integer fact cells for all
  11 canonical keys; multiple snapshots for the same archive are allowed
  (append-only, latest row wins), exact duplicate rows are rejected, and
  malformed header/row/unknown archive fails closed naming path and line/cell;
- `latest_matching_correction(rows, archive, mismatched)` selects the last
  row for `archive` and checks every `(fact, actual)` mismatched pair equals
  the row's value; returns matched row or deterministic reason naming archive,
  fact, expected row value/actual and missing/stale row. A latest row that
  does not match all current mismatches cannot be bypassed by an older row;
- `correction_row(archive, date, successor, reason, facts)` renders one TSV row
  in canonical `FACT_ORDER`.

Integrate into `cmake/check_architecture_docs.py`:

- parse ledger once per gate run if file exists; malformed ledger fails closed
  globally (normal static gate, `--check-change-facts`, `--write` refusal);
- per archived mismatch, keep `validate_amendment(change, mismatches)` first;
  if amendment errors exist, try ledger; pass if ledger resolves all
  mismatches (report `amended: ...`/`corrected by archive-fact-corrections.tsv`
  clearly), else fail naming both amendment reasons and ledger reason. Legacy
  archives without expected-facts unchanged;
- existing `amendment.md` acceptance/diagnostics and `--write` refusal rules
  stay intact; add `archive_fact_corrections.py` directly to self-test/fixture
  coverage rather than bloating check script. Update docs/quality-gates and
  architecture-rules/spec deltas.

### D4 — Deterministic closeout helper

Add `cmake/record_archive_fact_corrections.py` (<=250 lines):

```text
record_archive_fact_corrections.py --root DIR [--write --successor SLUG --date YYYY-MM-DD]
```

- Default read-only mode computes facts and checks all archived
  expected-facts records using the same `check_architecture_docs` rules
  (after/legacy amendment/ledger); exits 0 when all resolved, 1 when one or
  more need a ledger correction (printing archive names/count and the exact
  `--write` invocation), 2 on usage/malformed ledger/inputs; never writes.
- `--write` requires non-empty snake/kebab `successor` slug (existing active
  change directory or archived suffix) and ISO `date`; validates current ledger
  first; computes one full-fact snapshot row for every archived change whose
  `expected-facts.tsv` currently fails both `after` match, valid legacy
  amendment and matching latest ledger row (this includes older amendments
  whose recorded values are stale); appends rows sorted by archive name with
  `status=accepted`, `reason` naming successor closeout, atomic write; prints
  appended count. Second run appends zero (idempotent) because latest ledger
  rows match; never opens/edits files under `openspec/changes/archive/`.
- Tests use temporary fixture trees with multiple archived changes, legacy
  amendments, malformed ledger/date/successor, duplicate-run idempotence and
  gate verification; no real closeout write is required before archive.

### D5 — Capability, specs, docs, facts and verification

- Modify `quality/architecture-facts`:
  - replace requirement `Archived fact mismatches require a valid amendment`
    with `Archived fact mismatches require a valid amendment or ledger
    correction` via REMOVED+ADDED in the delta (same 5 scenario titles, bodies
    mention either path; legacy amendment rules unchanged);
  - modify `Archived changes with expected-facts are verified in static gates`
    (same title/5 scenario titles) to accept matching ledger correction in
    addition to valid amendment, with malformed ledger/stale row failing and
    `--write` refusal.
- Add new capability `quality/tooling-closeout-efficiency` (5 requirements /
  20 scenarios, floor 100.0) covering D1–D4 and final records/verification.
- Add ADR 0127 `docs/adr/0127-tooling-closeout-efficiency.md` (Accepted,
  2026-12-28) with exact module/test line counts, ledger grammar, legacy
  compatibility, helper command, measured closeout file reduction (prior 85
  amendment files/177 files -> one ledger file plus normal change docs) and
  rejected alternatives (keep monolithic generator; split tests without
  support; keep per-archive amendments or auto-edit them; global JSON ledger;
  accept all drift without corrections; add new public/tooling runtime).
- Add `tests/quality/tooling_closeout_efficiency_test.py` (generator split/
  size/acyclic output identity; maybe 8 scenarios) and
  `tests/quality/archive_fact_corrections_test.py` (ledger schema/matching/
  staleness/legacy/closeout helper/idempotence; 12 scenarios), each <=500
  lines, both CTest Python branches with skip-77; update existing
  generator/enforcement/runtime/config/suite tests for new module paths and
  split test owners; update `quality/traceability.tsv`/risk row (standard
  100.0 measured 20/20), `quality/ratchet.tsv` via script (never lower),
  `quality/scenario-map.tsv`, quality-gates summary, facts regions.
- Expected facts after archive: capabilities 244 -> 245, requirements
  1911 -> 1916, scenarios 5836 -> 5856, ADRs 125 -> 126, archived changes
  417 -> 418; modules 19, headers 553 (500+53), `source_cpp` 283, CLI 23
  unchanged; prior 86 archived `amendment.md` files stay untouched, this
  change's archive is accepted by ledger rows appended via helper.

## Risks / Trade-offs

- **Module split churn** — imports and textual assertions in gates/tests move;
  update every reference (`check_json_contract_generated.py`,
  `check_json_schema_enforcement.py`, `json_contract_generated_gate_test.py`,
  `json_schema_runtime_test.py`, `json_schema_compiled_data_*.py`) and verify
  all generated files remain byte-identical. Acyclic module boundaries are
  tested statically; helper ceilings prevent regression.
- **Ledger is a second closeout path** — two accepted mechanisms could drift
  or hide stale records; enforce strict schema, latest-row-wins, exact mismatch
  match, malformed fail-closed, and gate tests that both paths and failures
  are covered. Keep historical amendment precedence and documents explaining
  append-only status; never auto-edit archive files.
- **Closeout helper cannot be run before implementation** — implementation
  creates ledger header and helper/tests; only after archive closeout does the
  task run `--write --successor streamline-schema-tooling-closeout --date
  2026-12-28` to append rows for older archives; verify no amendment files
  changed and gate passes.
- **Tooling size ceilings are new** — choose measured ceilings with headroom
  (helper <=600, facade <=200, split test modules/support <=500) and record
  exact values in ADR 0127; the existing unsplit `json_schema_engine.py`
  (1 662) and `json_contract_generated_gate_test.py` (1 105) remain future
  follow-ups, out of scope to avoid a giant unrelated refactor.
- **No production behavior change** — Python-only static tooling/tests; no
  C++/schema/contract/public surface/hot-path/coverage implications beyond
  matrix test-count addition and ledger gate tests.

## Migration and verification

1. Create module split D1 and update gate/test imports; run generator `--check`
   and diff generated outputs/manifests byte-identical; record line counts.
2. Split compiled-data test D2; preserve 20 annotations, register CTest siblings
   and update traceability; run both suites.
3. Add ledger module/file/helper D3–D4; update `check_architecture_docs`
   integration and architecture-facts delta; run self-tests, gate/integration
   tests and closeout helper temp fixtures; verify current legacy 86 archives
   still pass unchanged (no amendment edits).
4. Add new capability tests, ADR 0127/docs/glossary/CHANGELOG/AGENTS/config and
   quality summary/facts updates; run strict OpenSpec validations, all static
   gates, targeted suites, CI tier, both coverage tiers and final sequential
   eight-cell matrix; archive change, run helper ledger append, regenerate
   facts/scenario map/ratchet/quality summary, confirm only one ledger file
   changed for archive corrections and clean tree.

## Open Questions

- None; exact measured module/test line counts and ledger row count are
  recorded during implementation, and the helper's required successor/date
  flags make closeout deterministic.
