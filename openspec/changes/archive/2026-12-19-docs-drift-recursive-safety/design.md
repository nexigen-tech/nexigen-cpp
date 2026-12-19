# Design

## Context

See `proposal.md`. `active_documents()` in `cmake/check_docs_links.py` explicitly
selects active Markdown from the repo root, `docs/*.md`, `docs/agents/*.md`,
`docs/articles/*.md` and `openspec/specs/**/*.md`. Two active Markdown files fall
outside that selection: `docs/articles/hw/can.md` (nested one directory deeper)
and `docs/safety/traceability.md` (whole `docs/safety/` subtree not selected).
A manual scan using the same parser/allowlist reports zero findings for both, so
extending scope does not require content rewrites.

## Goals / Non-Goals

**Goals:**

- Select all Markdown under `docs/articles/` recursively and all Markdown under
  `docs/safety/` recursively for the existing full prose checks (links,
  backticked paths, forbidden legacy tokens).
- Add fixture coverage proving nested article and safety files are scanned and
  that failures in them are reported with path, line, kind and detail.
- Keep the scope definition explicit (avoid whole-`docs/` recursion because
  `docs/specs` is a symlink to `../openspec/specs`).
- Use the new `--check-change-facts` closure helper for this change's own
  expected facts.

**Non-Goals:**

- Changing any gate rule, allowlist entry, parser behavior or output format.
- Scanning `docs/safety/rs-safety-r24-11.tsv` (TSV data owned by
  `check_safety_traceability.py`, not Markdown).
- Reworking `docs/adr/**`, dated analyses, `openspec/changes/archive/**` or
  `.doc` binaries; no production code/CMake/threshold/ADR changes.
- Adding new requirements/capabilities outside the one modified `quality/docs-drift`
  requirement (one added scenario).

## Decisions

### D1. Explicit recursive subtrees, not whole-`docs/` recursion

In `active_documents()` replace:
- `docs/articles/*.md` collection with `sorted(articles.rglob("*.md"))`;
- add `safety = docs / "safety"; candidates.extend(sorted(safety.rglob("*.md")))`
when `safety.is_dir()`.

Do not use `docs.rglob("*.md")`: `docs/specs` is a symlink to
`../openspec/specs` (already scanned explicitly through `openspec/specs/**`),
and recursive traversal could duplicate specs or follow the symlink into the
same tree; the explicit whitelist keeps historical `docs/adr/` excluded by
design (allowlist) and active directories intentional. Keep the existing
`sorted`/dedup behavior via the `unique` set and allowlist filter.

Update the module docstring bullets to say
`docs/articles/**/*.md` and `docs/safety/**/*.md` are active prose.

### D2. `docs/safety/` scope decision

`docs/safety/traceability.md` is an active review document with Markdown links
(`rs-safety-r24-11.tsv`) and backticked paths; it belongs with active prose and
should get the same drift guard as other docs. It is currently clean. The
existing safety gate (`cmake/check_safety_traceability.py`) keeps owning table
semantics; the docs-drift gate only adds its generic link/path/token checks.
`docs/safety/rs-safety-r24-11.tsv` is excluded by extension (Markdown only).
No allowlist entry is needed for these files.

### D3. Tests and docs updates

- `cmake/check_docs_links.py --self-test` fixture: add
  `docs/articles/hw/deep.md` (clean nested article) and
  `docs/safety/traceability.md` (clean safety doc) to the passing fixture;
  add failure cases for each scope covering broken link, missing backticked path
  and forbidden token. Keep the existing clean-pass and allowlist/fail-closed
  checks.
- `tests/quality/docs_drift_gate_test.py`: setUp creates
  `docs/articles/hw/deep.md` and `docs/safety/traceability.md` as clean
  baselines (with a relative link that resolves) and adds tests:
  - nested article broken link, missing path and forbidden token each fail with
    the nested path;
  - safety doc broken link, missing path and forbidden token each fail with
    `docs/safety/traceability.md`;
  - clean baseline including both still passes and read-only invariant holds.
- `docs/agents/quality-gates.md`: update the `Docs drift` table row and
  section text to list `docs/articles/**/*.md` and `docs/safety/**/*.md`; no
  behavior/command changes.
- `quality/traceability.tsv`: update `quality/docs-drift` note to mention nested
  article and safety scope; no new CTest names.
- `openspec/changes/docs-drift-recursive-safety/specs/quality/docs-drift/spec.md`
  holds the full MODIFIED requirement block (existing requirement title) with
  the expanded list and one added scenario; requirement count unchanged,
  scenario count +1.

### D4. Facts and closure

- Add `expected-facts.tsv` (`before`: capabilities 198, requirements 1521,
  scenarios 4332, ADRs 56, archived_changes 332, modules 19, headers 620/567/53,
  source_cpp 249, cli_tools 20; `after`: scenarios 4333, archived_changes 333,
  everything else equal).
- Before archive run `python3 cmake/check_architecture_docs.py --root .
  --check-change-facts openspec/changes/docs-drift-recursive-safety` (active
  baseline matches), then archive, `--write` the five fact regions, and run the
  same command on `openspec/changes/archive/2026-12-19-docs-drift-recursive-safety`
  expecting `archived; after matches`.
- `check_docs_links.py --root .` should report **277 active document(s)**
  (previous 275 + 2). No C++ build/coverage rerun is required.

## Risks / Trade-offs

- **Symlink recursion pitfalls** → Do not rglob the `docs/` root; recurse only
  `docs/articles` and `docs/safety` which contain no symlinked directories.
- **Safety doc false positives** → `docs/safety/traceability.md` already passes
  a manual full scan; fixture tests cover safety failures and allowlist
  behavior remains unchanged.
- **Facts drift** → expected-facts.tsv and `--check-change-facts` enforce
  before/after values; `--write` only changes facts regions.
- **Scope creep** → edits limited to gate scope/tests/docs/spec delta/facts/
  CHANGELOG; no rule or allowlist changes.

## Verification

- `openspec validate docs-drift-recursive-safety --strict`.
- `python3 cmake/check_docs_links.py --root .` → `docs-links: ok (277 active
  document(s) checked)`; `--self-test` passes.
- `python3 tests/quality/docs_drift_gate_test.py` — all tests pass (existing 32
  + new nested/safety cases).
- `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_traceability.py --root .`, `scripts/run-quality-gates.sh`
  — green.
- `--check-change-facts` active pass before archive and archived pass after
  archive; facts regions report only `scenarios 4332 → 4333` and
  `archived_changes 332 → 333`.
