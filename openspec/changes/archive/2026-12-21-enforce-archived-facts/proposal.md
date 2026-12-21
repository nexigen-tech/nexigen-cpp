# Proposal

## Why

The archive-facts rule is currently **disciplinary**: the normal
architecture-docs gate (`python3 cmake/check_architecture_docs.py --root .`,
run by `scripts/run-quality-gates.sh`, the git hooks, CTest and
`scripts/validate.sh`) checks `expected-facts.tsv` for active changes only.
Archived changes are checked only by the explicit selected-change helper
`--check-change-facts <dir>`, which the fast ladder deliberately does not run.

That allowed `mutation-wave1` to archive with `adrs 68 → 69` and
`archived_changes 352 → 353` while leaving **21 archived changes** failing
`--check-change-facts` (including the immediately preceding
`tidy-critical-burndown`, which had no amendment at all). The defect was found
only during the post-change architecture review and repaired by a separate
bookkeeping commit (`b976b2e`) with append-only amendments and references. A
process rule in `docs/agents/quality-gates.md` alone cannot prevent the next
archive from silently leaving a stale tail.

Baseline on clean `HEAD b976b2e` (2026-12-21): 19 modules, 620 headers
(567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 525 requirements, 4 351 scenarios, 69 ADRs, 353 archived changes; no active
changes. All 22 archived changes with `expected-facts.tsv` currently pass
`--check-change-facts` (21 of them via amendments).

## What Changes

- **Enforce archived `expected-facts.tsv` in the normal architecture-docs
  gate.** Extend `cmake/check_architecture_docs.py` so the default check mode
  validates every archived change under `openspec/changes/archive/<date>-<slug>`
  that carries `expected-facts.tsv`:
  - parse the file strictly (missing/malformed/duplicate/unknown/non-integer
    facts fail closed naming the archive-relative path and row/key);
  - compare the `after` column with computed facts;
  - on mismatch, accept only a valid append-only `amendment.md` under the
    existing amendment rules (`Date:`, `Status:`, structured `<fact>: <actual>`
  line for every mismatched fact, exact `amendment.md` reference from
  `proposal.md`/`design.md`/`tasks.md`), otherwise fail naming the archive
    path, fact expected/actual and amendment error;
  - archived legacy changes without `expected-facts.tsv` remain accepted.
  The check runs automatically from `scripts/run-quality-gates.sh`, the
  git hooks, CTest `nexigen_architecture_docs_gate` and
  `scripts/validate.sh`; no new entrypoint is required.
- **Keep `--write` fail-closed:** `--write` SHALL refuse to rewrite generated
  facts regions while any active **or archived** change-fact error exists,
  printing the change errors before returning 1.
- **Keep `--check-change-facts <dir>` unchanged** as the read-only
  selected-change comparator (active before/after, archived after/amendment);
  it remains useful for close-out diagnostics and explicit checks.
- **Add a spec delta for `quality/architecture-facts`:** one new requirement
  (`Archived changes with expected-facts are verified in static gates`) with
  scenarios for stale-without-amendment failure, valid-amendment pass, legacy
  archive acceptance, malformed archived facts failure and `--write` refusal.
  No existing requirement or scenario is removed.
- **Tests:** extend `cmake/check_architecture_docs.py --self-test`,
  `tests/quality/architecture_docs_gate_test.py` and
  `tests/quality/architecture_facts_integration_test.py` to cover the new
  archived-change gate failures/successes and the shared-runner/CTest
  behavior on a temporary tree.
- **Decision record and documentation:** add
  `docs/adr/0071-archive-facts-static-gate.md` (Accepted, 2026-12-21) and
  update `docs/agents/quality-gates.md` (Archive facts verification,
  Architecture documentation parity and the shared-runner comment), the
  `quality/architecture-facts` note in `quality/traceability.tsv`, and
  `CHANGELOG.md`. The old wording that the fast ladder deliberately does not
  check archived facts is removed; item 7 still requires successor amendments
  in the same commit, now enforced mechanically rather than by discipline.

## Capabilities

### Modified Capabilities

- **`quality/architecture-facts`** — adds one requirement and five scenarios
  for static-gate verification of archived changes with `expected-facts.tsv`.
  The main spec gains `requirements 1525 → 1526` and
  `scenarios 4351 → 4356` on archive; existing requirements/scenarios remain
  unchanged.

## Impact

- **Tooling:** `cmake/check_architecture_docs.py` (new archived-change scan,
  `--write` refusal, docstring/help); `scripts/run-quality-gates.sh` header
  comment only; no change to `scripts/validate.sh`, CI workflow or CTest
  registration needed because they already run the default gate.
- **Specs:** `openspec/specs/quality/architecture-facts/spec.md` via the
  change delta (one new requirement, five scenarios).
- **Tests:** `tests/quality/architecture_docs_gate_test.py`,
  `tests/quality/architecture_facts_integration_test.py`, and the
  `check_architecture_docs.py --self-test` scenarios.
- **Docs/records:** `docs/adr/0071-archive-facts-static-gate.md`,
  `docs/agents/quality-gates.md`, `quality/traceability.tsv`,
  `CHANGELOG.md`, and the generated facts regions in `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview-rus.md`,
  `docs/project-overview.md` and `README.md` refreshed after archive.
- **No production code, headers, `src/`, `tools/`, CMake targets, coverage
  exclusions, compile budgets, test-cycle budgets or ratchet thresholds
  change.**
- **Gates:** `openspec validate enforce-archived-facts --strict`;
  `python3 cmake/check_architecture_docs.py --self-test`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `python3 tests/quality/architecture_docs_gate_test.py`;
  `python3 tests/quality/architecture_facts_integration_test.py`;
  `python3 cmake/check_architecture_docs.py --root . --check-change-facts`
  on all 22 archived changes with `expected-facts.tsv`;
  `scripts/run-quality-gates.sh`; `scripts/validate.sh --tier ci`;
  coverage tiers and the full sequential eight-cell test matrix with `-j 64`.
- **Expected facts after archive:** modules 19, headers 620 (567 public + 53
  detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  **1 525 → 1 526**, scenarios **4 351 → 4 356**, ADRs **69 → 70**,
  archived changes **353 → 354**.
