# Proposal

## Why

`docs/agents/quality-gates.md#archive-facts-verification` now records the rule
for post-archive facts verification, but the rule is only prose:

- every change must manually compare expected facts in `proposal.md`,
  `design.md` and `tasks.md` with `check_architecture_docs.py --show-facts`;
- after archive the implementer must re-run the comparison and remember to
  refresh fact regions with `--write`;
- when a post-archive mismatch is allowed, the amendment requirement is only
  described in prose (the `docs-residual-sync-rus-export` amendment was written
  by hand and checked by a one-off inspection).

A missed comparison leaves the tree in exactly the state `archive-integrity-reconcile`
had to repair: stale expectations, a main spec that no longer matches the
archived delta, and facts that only match in `CHANGELOG.md`. The existing
`cmake/check_architecture_docs.py` already computes the canonical facts from
tracked files, so it is the natural place to make the closure check mechanical.

## What Changes

- **Add a machine-readable close-out contract for changes.** Every active change
  carries `openspec/changes/<slug>/expected-facts.tsv` with header
  `# fact<TAB>before<TAB>after` and one non-negative integer row for every
  canonical fact key (`modules`, `headers_total`, `headers_public`,
  `headers_detail`, `source_cpp`, `cli_tools`, `capabilities`, `requirements`,
  `scenarios`, `adrs`, `archived_changes`).
- **Extend `cmake/check_architecture_docs.py` with `--check-change-facts <dir>`.**
  - Resolve the directory as `openspec/changes/<slug>` (active) or
    `openspec/changes/archive/<date>-<slug>` (archived) and classify the phase
    from its path.
  - Active phase: computed facts must equal `before`; mismatch exits 1 naming
    the fact, expected and actual values; success exits 0 listing the expected
    `after` values. Active changes never accept an amendment.
  - Archived phase: computed facts must equal `after`; mismatch exits 1 unless a
    valid `amendment.md` exists (see below), in which case exit 0 reports the
    mismatched facts as amended.
  - Missing or malformed `expected-facts.tsv` (absent file, wrong header, missing
    or duplicate fact, non-integer/negative value, extra fact) exits 2 naming the
    file and row or missing key, with no writes.
  - Amendment validation: `amendment.md` must exist and be non-empty, contain a
    `Date:` line with an ISO date and a `Status:` line, mention every mismatched
    fact name (underscore or space form) and its actual value, and be referenced
    as `amendment.md` in at least one of the change's `proposal.md`,
    `design.md` or `tasks.md`. Otherwise exit 1 naming every failed condition.
  - The mode is read-only and shares the existing single fact extraction in
    `cmake/check_architecture_docs.py`; it does not change existing gate modes.
- **Test the mode mechanically.** Extend `cmake/check_architecture_docs.py
  --self-test`, `tests/quality/architecture_docs_gate_test.py` and
  `tests/quality/architecture_facts_integration_test.py` with active/archived
  match, active mismatch, malformed expected-facts, valid/invalid/unreferenced
  amendment and read-only scenarios; keep the existing
  `nexigen_architecture_docs_gate*` CTest entries and traceability row.
- **Document the mechanical closure contract.** Update
  `docs/agents/quality-gates.md` (`Archive facts verification` and the
  architecture-facts command block) to require `expected-facts.tsv` and to name
  `--check-change-facts` as the closure command; state that fast static gates do
  not run it because it is a close-out check for a selected change.
- **Record this change's own expected-facts.tsv and close out in order.**
  Before archive, `--check-change-facts openspec/changes/change-closure-facts`
  verifies `before` matches (`198 / 1519 / 4325 / 330`); after archiving and
  `--write`, the archived path verifies `after` (`requirements 1521`,
  `scenarios 4332`, `archived_changes 331`).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `quality/architecture-facts`: expected change facts are verified against
  computed facts in active/archived phases, missing/malformed data fails
  closed, and archived mismatches pass only with a valid referenced
  `amendment.md`.

## Impact

- **Files:** `cmake/check_architecture_docs.py`,
  `tests/quality/architecture_docs_gate_test.py`,
  `tests/quality/architecture_facts_integration_test.py`,
  `docs/agents/quality-gates.md`, `quality/traceability.tsv` (note update),
  `CHANGELOG.md`, the new change's `expected-facts.tsv` and
  `specs/quality/architecture-facts/spec.md` delta, plus generated fact regions
  after archive (all five facts blocks).
- **Runtime / latency / memory:** none. No C++ source, public header, CMake
  target, gate threshold, coverage floor or `.doc` binary changes; the Python
  checker runs only on developer/CI invocation and reuses `collect_facts`.
- **Expected facts after archive:** capabilities `198` unchanged, requirements
  `1519 → 1521` (+2), scenarios `4325 → 4332` (+7), archived changes
  `330 → 331`; ADRs 56, modules 19, headers 620 (567 public + 53 detail),
  `source_cpp` 249 and `cli_tools` 20 unchanged.
- **Verification:** `openspec validate change-closure-facts --strict`,
  `python3 cmake/check_architecture_docs.py --root . --self-test`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 tests/quality/architecture_docs_gate_test.py`,
  `python3 tests/quality/architecture_facts_integration_test.py`,
  `python3 cmake/check_docs_links.py --root .`,
  `scripts/run-quality-gates.sh`, and the pre-/post-archive
  `--check-change-facts` invocations for this change.
