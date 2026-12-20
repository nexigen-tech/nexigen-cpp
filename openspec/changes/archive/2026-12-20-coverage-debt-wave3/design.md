# Design

## Context

See `proposal.md`. This is a small, focused residual-coverage wave after
`coverage-viewer-tiers`, `coverage-debt-wave2` and `test-architecture-hygiene`.
The single source of thresholds is `quality/ratchet.tsv`; `coverage_report.py`
scores product sources only (tool-colocated tests are a separate test-only
class since ADR 0061), and `cmake/coverage-exclusions.tsv` has no test-source
rows. No new metric family, spec behavior or production logic is introduced.

Current dated rows (floors/targets):
- `coverage.module.com app 94.8 96.7 2027-03-31`;
- `coverage.file include/nexigen/phm/claim_publisher.hpp 82.8 99.0 2027-03-31`;
- `coverage.file include/nexigen/phm/supervised_entity.hpp 94.4 99.0 2027-03-31`;
- `coverage.file src/chrono/time_sync_monitor.cpp 98.2 99.0 2027-03-31`.

Residual `com` debt from ADR 0058 is 78 uncovered defensive lines; the
`test-architecture-hygiene` baseline measured product-only viewer/tool
coverage at canview 89.7 %, logview 91.3 %, videoview 92.8 %, tools 94.0 %
(COM) and com-viewers 95.3 %, with floors 89.2 / 88.0 / 88.0 / 94.0 / 95.2.

## Goals / Non-Goals

**Goals:**

- Reach every dated target with deterministic tests in existing suites:
  COM `app` line ≥ 96.7 %, three file floors ≥ 99.0 %.
- Audit the 78 `com` defensive lines: test reachable error/failure branches
  and record genuinely unreachable/OS-specific arms by file/line/reason in ADR
  0063 without exclusions.
- Ratchet measured values only: collapse achieved dates and optionally raise
  viewer/tool/com floors to measured product-only minima; no lower floors and
  no exclusion-table changes.
- Keep every production file/header/source, control flow, public API, CLI
  output and compile-surface metric unchanged.

**Non-Goals:**

- No new coverage categories, branch-gate policy changes, coverage report
  semantics, test-only classification changes or denominator tuning.
- No work on mutation scores, scenario traceability, compile-surface wave 4
  or product backlog (separate changes).
- No new test executable targets, production helpers or optimization changes;
  prefer extending existing test files and functions (`NX_CHECK` assertions
  with CCN ≤ 12 target/15 hard).

## Decisions

### D1. App COM target: ≥ 96.7 %

- Capture fresh `build-coverage-com` gcov per-file uncovered lines for
  `coverage.module.com app` before editing; record the top files/counts in ADR
  0063.
- Add focused assertions to existing `tests/app/` (and COM-gated app test
  files) covering only uncovered production branches: built-in COM
  application/policy instantiation and error rollback, telemetry-core/signal
  setup failures, supervision settings/readiness failures, settings/bootstrap
  diagnostics, application input/output store/drain/loss paths and remaining
  policy hook failures. Each added test must genuinely execute the production
  branch; no marker-only/test-line inflation and no production edits.
- Measure `coverage.module.com app` in the canonical COM coverage tree until
  ≥ 96.7 %. If short, add more tests for the next lowest uncovered file; never
  add an exclusion or lower a floor.

### D2. Dated file floors: ≥ 99.0 % each

- For `include/nexigen/phm/claim_publisher.hpp` (82.8 → 99.0): extend existing
  PHM tests (`tests/phm/phm_test.cpp` and existing COM/non-COM PHM test
  binaries) to exercise claim publish/create/lease/health/abort/error return
  paths, malformed/overlong identity and transport failure branches actually
  present in the header; preserve existing assertions. Check whether its test
  target is registered for both coverage trees; do not add exclusions.
- For `include/nexigen/phm/supervised_entity.hpp` (94.4 → 99.0): extend existing
  PHM/exec tests for checkpoint/health/ready/recovered/rejected/expired guard
  and transport-error branches; verify COM and non-COM targets.
- For `src/chrono/time_sync_monitor.cpp` (98.2 → 99.0): extend existing chrono
  time-base tests (`tests/chrono/time_base_test.cpp` / time-sync tests) for
  monitor state/timeout/clock-fault/error branches; use deterministic injected
  clocks where required, not sleeps.
- Measure each file gate from `coverage_report.py` output in the canonical
  tree; if a file target is impossible because a branch is genuinely
  unreachable/platform-only, stop and record the exact measured floor and
  rationale in ADR 0063 instead of adding an exclusion; do not claim target met
  without measured ≥ 99.0 %.

### D3. `com` residual triage

- Use the fresh COM gcov/file list to enumerate the 78 uncovered lines from
  ADR 0058 (event time source, raw subscriber, event consumer/set/waitset,
  field, publisher/transport and schema paths). Add deterministic tests for
  every reachable branch in existing `tests/com/` suites, preserving all
  existing tests and no new compiled targets unless unavoidable (prefer
  existing binaries/support).
- For each line proven unreachable (platform-defensive guard, impossible
  state-check, injected-fault-only or compile-time branch), record
  `path:line` and reason in ADR 0063 residual section. Do not add entries to
  `cmake/coverage-exclusions.tsv`; do not lower `coverage.module com` or branch
  floor. If measured line coverage improves, optionally raise
  `coverage.module com` floor to the measured minimum (target = floor, date `-`,
  ADR 0063) as a ratchet improvement only.

### D4. Ratchet, artifacts and verification

- Once measured met, update only:
  - `coverage.module.com app`: final measured floor ≥96.7, target same, date
    `-`, adr `0063-coverage-debt-wave3.md`;
  - three file rows: final measured floor ≥99.0, target same, date `-`, adr
    `0063-coverage-debt-wave3.md`;
  - optional positive raises `coverage.module canview/logview/videoview`,
    `coverage.module tools`, `coverage.module.com tools` to measured
    product-only minima (floor=target=min, date `-`, adr 0063); only if both
    enforcing trees meet; never lower any row and leave all untouched rows
    unchanged. Keep aggregate rows/ratchet schema; `check_ratchet.py` must
    accept the result.
- ADR 0063 (`docs/adr/0063-coverage-debt-wave3.md`, Accepted, 2026-12-20)
  records baseline, fresh gcov per-file counts, test/file mapping, evidence
  commands/times, residual `com` classification, final ratchet table and
  rejected alternatives (exclusions/floor lowering/test-denominator tricks).
  No spec delta; `.openspec.yaml` uses `skip_specs: true`.
- Update `docs/agents/quality-gates.md` (coverage sections, dated target
  closure, viewer/tool floors, residual `com` status), `docs/architecture.md`,
  `docs/project-brief.md`, project overviews (current stats/residual) and
  Russian paired `.doc` if edited, `quality/traceability.tsv` `quality/coverage`
  note, `CHANGELOG.md`.

## Verification

- `openspec validate coverage-debt-wave3 --strict` (skip_specs).
- Targeted existing test binaries: `nexigen_app_tests`,
  `nexigen_app_policies_com_tests`/COM app tests, `nexigen_phm_tests`,
  `nexigen_chrono_tests`, `nexigen_com_*`, and script/quality tests; all new
  functions ≤ CCN 12 target/15 hard; no assertions removed.
- `python3 cmake/check_ratchet.py --root .` accepts raised/closed rows;
  `check_traceability.py`, `check_architecture_docs.py --root .`,
  `check_docs_links.py`, `check_vocabulary.py`, `scripts/run-quality-gates.sh`.
- Canonical coverage tiers sequentially with `-j 64`
  (`scripts/validate.sh --tier coverage` and `--tier coverage-com` with
  `NEXIGEN_ICEORYX2_SOURCE_DIR` for COM) verify every old/new floor and
  exact file targets; record covered/total/branch, test counts and wall times.
- Full sequential `scripts/run-test-matrix.sh -j 64` all 8 cells PASS, zero
  failures, only existing named skips; record in ADR 0063/CHANGELOG; no
  generated logs committed.
- After archive refresh facts and run `--check-change-facts`; facts:
  requirements 1 524, scenarios 4 348, headers 620 (567+53), `source_cpp` 249,
  CLI tools 20, modules 19, capabilities 198 unchanged; ADRs 61 → 62,
  archived changes 341 → 342.
