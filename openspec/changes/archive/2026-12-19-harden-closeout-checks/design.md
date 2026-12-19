# Design

## Context

See `proposal.md`. `cmake/check_architecture_docs.py` now validates active
change `expected-facts.tsv` presence/schema in the normal gate and validates
amendments via `Date:`/`Status:`, exact reference token and free-text fact/value
presence. The normal gate already computes `facts` through `collect_facts()`
before calling `check_active_changes(root)`, so comparing the active `before`
column costs no extra scan. Existing real amendment
`openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export/amendment.md`
contains the structured line `- requirements: **1519**` (matching the
line-oriented rule) and the integration regression fixture appends
`- requirements: **<actual>**` / `- archived changes: **<actual>**` lines.

## Goals / Non-Goals

**Goals:**

- Make the normal architecture-docs gate fail on active `before` mismatches,
  with a clear per-fact diagnostic, in both check and `--write` modes.
- Make archived amendment fact evidence structured and line-oriented:
  start-of-line `<fact>: <actual>` or `<fact> = <actual>` (optional bullet,
  backticks/markdown bold allowed), rejecting prose-only mentions.
- Keep backward compatibility with the real archived amendment and existing
  exact-reference, overlap and fail-closed rules.

**Non-Goals:**

- Changing `--check-change-facts` phase semantics, schema, output for existing
  match/mismatch cases, or archive legacy acceptance.
- Re-validating all archived changes in the fast ladder; the normal gate checks
  active changes only (`before` equality), while archived `after`/amendment
  verification remains selected-change `--check-change-facts`.
- Rewriting old archived amendments; production code, CMake targets, thresholds,
  coverage or ADRs.

## Decisions

### D1. Active `before == computed` inside `check_active_changes`

Change signature to
`check_active_changes(root: Path, facts: dict[str, int] | None = None) ->
list[str]`. When `facts is None`, call `collect_facts(root)` (using default
table) and return any fact-extraction errors; `run()` passes its already
computed `facts` to avoid double extraction.

Per active directory:
1. Missing/malformed `expected-facts.tsv` errors stay exactly as currently
   implemented (`openspec/changes/<slug>/expected-facts.tsv: ...`).
2. For a valid file, compare every `FACT_ORDER` key: if
   `expected[key][0] != facts[key]`, append
   `f"openspec/changes/{change.name}/{EXPECTED_FACTS_NAME}: {key}: expected before {expected[key][0]}, actual {facts[key]}"`.
   If a computed fact key is absent from `facts`, append
   `f"openspec/changes/{change.name}: computed fact '{key}' is unavailable"`
   (defensive; `collect_facts` normally supplies all keys).
3. Keep sorted directory order and `archive` exclusion; archived legacy
   changes remain accepted.

`run()` continues to compute `facts` first, then `active_errors =
check_active_changes(root, facts)`. In check mode errors are appended to the
normal `architecture-docs` error list (summary `architecture-docs: N
mismatch(es)`); in `--write` mode, if `active_errors` is non-empty, print each
error and `architecture-facts: N mismatch(es)` and return 1 before rewriting any
document. `--show-facts`, `--self-test` and `--check-change-facts` remain
untouched.

### D2. Structured amendment fact entries

Add a line-oriented validator helper, e.g.:

```
def _has_structured_fact_line(text: str, key: str, actual: int) -> bool:
    fact = r"[ _]+".join(re.escape(part) for part in key.split("_"))
    pattern = re.compile(
        rf"^\s*(?:[-*]\s+)?[`*]*{fact}[`*]*\s*[:=]\s*[`*]*{actual}[`*]*(?![0-9A-Za-z])",
        re.I | re.M)
    return pattern.search(text) is not None
```

For each mismatched `(key, actual)`, `validate_amendment` calls this helper;
if false, append one deterministic reason
`f"missing structured fact line for `{key}` with actual value {actual}"`
(replacing the separate "missing mismatched fact name" and "missing actual
value" reasons). Keep `Date:`/`Status:` lines, non-empty file, exact
`AMENDMENT_REFERENCE` token check and dedup ordering. Note: `[`*]*` is the
literal character class of backtick and asterisk; the task must implement a
syntax-valid pattern (or equivalent parser) and tests prove accepted/rejected
forms.

Accepted line forms (case-insensitive fact with `_` or spaces):
`requirements: 1519`, `- requirements: **1519**`,
``- `requirements`: 1519``, `requirements = 1519`,
`archived changes: **331**`, optional trailing text after the value
(e.g. `- requirements: 1519 (after split)`). Rejected:
`requirements actual 1519` (prose), `the requirements count is 1519`,
`- requirements: 999`, `old-amendment.md` reference, missing Date/Status.
The existing real amendment `- requirements: **1519**` passes.

### D3. Tests and docs

- `--self-test`: update active-change calls to pass explicit synthetic `facts`;
  add a mismatch case (`before` changed -> error names path/fact/expected/actual)
  and keep valid/missing/malformed cases; update amendment self-test fixtures to
  structured lines and add prose-only rejection + accepted bold/bullet/path
  cases; remove expectations for the old two-message fact/value reasons.
- `tests/quality/architecture_docs_gate_test.py`:
  - add normal-gate tests: active `before` mismatch fails with
    `expected before <N>, actual <M>`; `--write` refuses to rewrite stale fact
    region when active before mismatches; valid active with before==facts passes;
  - update every amendment fixture from `requirements actual N` to structured
    lines; add test where prose-only mention (`requirements actual N` or
    `the requirements count is N`) fails with
    `missing structured fact line for \`requirements\` with actual value N`;
    verify bold/bullet and `=` forms pass; keep exact-reference tests.
- `tests/quality/architecture_facts_integration_test.py`: update fixture
  amendment text to `- requirements: {facts['requirements']}`; update real
  amendment regression to detect structured fact lines (not any-number regex)
  and append `- requirements: **<actual>**` / `- archived changes: **<actual>**`
  only when the structured pattern is absent; keep existing tests green.
- `docs/agents/quality-gates.md`:
  - Archive facts verification: normal check now also requires active `before`
    values equal computed facts (mismatch fails naming path/fact/expected/actual;
    `--write` refuses); `--check-change-facts` remains the full selected-change
    comparator (including archived after/amendment) and fast ladder still does
    not run it.
  - Item 3: require a structured start-of-line fact entry
    `<fact>: <actual>` or `<fact> = <actual>` (optional `-`/`*` bullet and
    markdown backticks/bold; case-insensitive, underscores or spaces); prose
    mentions and wrong values do not count; exact `amendment.md` reference
    rule unchanged.
- `quality/traceability.tsv`: update `quality/architecture-facts` note to
  mention active before equality and structured amendment lines.
- **Facts:** delta modifies the two existing requirements and adds 2 scenarios
  (`Active before facts must match computed values`, `Prose-only fact mention is
  not a structured line`), so pre-archive facts are 198/1522/4337/56/334 and
  post-archive 198/1522/4339/56/335. Add `expected-facts.tsv`; run active and
  archived `--check-change-facts`; refresh five fact regions with `--write`.

## Risks / Trade-offs

- **Structured amendment line may reject older free-form amendments** →
  existing real archived amendment uses `- requirements: **1519**` which is
  accepted; the integration regression fixture is updated to check structured
  lines; no archived file needs editing.
- **Regex markdown tolerance** → allow optional backticks/bold around fact and
  value, optional bullet, `_` or spaces, and trailing text; fixture tests pin
  accepted/rejected forms explicitly.
- **Active before check vs in-progress changes** → `before` is defined as the
  close-out baseline (current computed tree before archive/spec merge); direct
  main-spec edits that change counts must update `before` deliberately, which
  is the intended fail-closed behavior. `--write` cannot hide a mismatch.
- **No production/perf impact** → Python-only read-only checks; no C++/CMake/
  threshold changes.

## Verification

- `openspec validate harden-closeout-checks --strict`.
- `python3 cmake/check_architecture_docs.py --root . --self-test` — passes.
- `python3 tests/quality/architecture_docs_gate_test.py` and
  `python3 tests/quality/architecture_facts_integration_test.py` — all pass.
- `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`, `scripts/run-quality-gates.sh`
  — green with this change's valid `expected-facts.tsv`; an active mismatch
  fixture fails the shared runner.
- `--check-change-facts` active pass before archive (`before = 198 / 1522 /
  4337 / 334`) and archived pass after archive (`after = 198 / 1522 / 4339 /
  335`).
