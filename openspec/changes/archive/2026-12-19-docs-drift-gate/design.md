# Design

## Context

The `docs-desync-sync` audit fixed active documentation and proved the checks manually, but the repository's static quality path has no mechanical guard against the same drift returning. Existing gates follow a shared pattern: a standalone Python script under `cmake/`, fixture tests under `tests/quality/`, registration in `scripts/run-quality-gates.sh` and `tests/CMakeLists.txt`, and entries in `docs/agents/quality-gates.md`. The gate must be data-driven so historical records, runtime-generated artifact names and legitimate terminology exceptions stay reviewable.

## Goals / Non-Goals

**Goals:**

- Add a deterministic, stdlib-only Python drift gate (`cmake/check_docs_links.py`) with a reviewed allowlist data file (`cmake/docs-drift-allowlist.txt`).
- Audit active Markdown links, backticked source/documentation paths and forbidden legacy tokens over the same active-doc scope used by the documentation sync audit.
- Fail closed on missing/malformed allowlist or configuration, and report findings as `path:line: kind: detail`.
- Wire the gate into `scripts/run-quality-gates.sh` and CTest with fixture-level tests covering both failures and clean trees.
- Update gate documentation, traceability binding and generated architecture facts.

**Non-Goals:**

- Rewriting active documentation content beyond what is needed to make the new gate green.
- Auditing historical records (`docs/adr/**`, archived changes, dated analysis files) or `docs/articles/`.
- Adding a new `release_bar.py` row: the gate joins the existing `static-depth` gate through `scripts/run-quality-gates.sh`.
- Changing C++ sources, public headers, runtime behavior or build targets.

## Decisions

1. **Standalone script with `--root` and `--self-test`.** Follow the existing `cmake/check_*.py` convention so the gate can run from the shared static runner, CTest, and fixture tests over temporary roots. Keep it Python-stdlib-only and read-only: no network, no writes, no compiled artifacts.
2. **Explicit active-document inventory.** The gate derives the scope from `README.md`, `TODO.md`, `GLOSSARY*.md`, top-level active `docs/*.md`, and `docs/agents/*.md`, excluding the documented historical files and closed `TODO.md` checklist entries. `docs/articles/` stays outside this gate because the documentation-sync audit did not migrate that corpus; future adoption can add it through an allowlist-free migration change.
3. **Link check by target resolution.** Parse inline Markdown links outside fenced code blocks, skip external schemes and fragment-only links, strip the fragment and resolve relative targets against the containing document's directory. A missing target reports `path:line: link: target`. This matches the manual audit and avoids a Markdown renderer dependency.
4. **Backticked path check with bounded resolution.** Inspect inline code tokens that name `.hpp`, `.cpp`, `.h`, `.sh`, `.py`, `.cmake`, `.md`, `.tsv`, `.txt`, `.yml` or `.yaml` paths containing `/`; resolve against the repository root, `include/<path>`, `include/nexigen/<path>` and the document directory; strip trailing punctuation and `:line` suffixes. Skip placeholders, globs, URLs and externally installed dependencies (`nlohmann/json.hpp`, `iox2/iceoryx2.hpp`). Runtime-generated artifacts are exempt through the allowlist data file, not hard-coded prose.
5. **Forbidden-token regex with data allowlist.** Encode the documented legacy name mapping as token patterns and use `cmake/docs-drift-allowlist.txt` (tab-separated `kind`, `pattern`, `reason`) for historical files, runtime artifact patterns, external dependencies and legitimate contextual exceptions such as synchro `runner` terminology or execution-manager manifest keys. A malformed row or missing allowlist exits non-zero and names the path/row rather than weakening checks.
6. **Fixture-first verification.** Add `tests/quality/docs_drift_gate_test.py` using temporary trees to assert broken links, missing paths, forbidden tokens, each allowlist category, historical exclusion, closed-TODO exclusion, missing-allowlist failure and clean-tree success. Register both the repository gate and fixture suite in CTest, and invoke the gate from `scripts/run-quality-gates.sh`.
7. **Documentation and budget updates.** Add the gate to `docs/agents/quality-gates.md`, update the static-depth gate descriptions/count in the overview and architecture documents, add the `quality/docs-drift` row to `quality/traceability.tsv`, and refresh facts with `python3 cmake/check_architecture_docs.py --root . --write` after the new capability exists.

Memory/concurrency: the gate is a cold developer/CI Python tool; it has no memory layout, `alignas(64)`, shard sizing, atomics, `std::memory_order` choices or runtime latency impact.

## Risks / Trade-offs

- **False positives on prose or placeholders** → restrict path checks to slashed tokens with documented extensions, skip globs/placeholders/URLs, and lock the rules with fixture tests.
- **Allowlist creep** → store one narrow target/reason per tab-separated row and review diffs; historical exclusions stay explicit and tested.
- **New capability shifts facts/traceability gates** → include the traceability row update and `check_architecture_docs.py --write` in the implementation tasks and re-run all static gates.
- **`docs/articles/` remains unguarded** → record it as a known boundary; adopting it requires a separate content-sync change.
