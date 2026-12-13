# Proposal

## Why

`cmake/layering-baseline.tsv` still carries **16 `core-detail-count` rows** that allow up to
**73** `nexigen/core/detail` includes across 16 modules. The tree contains **zero** such
includes: `promote-core-shared-utilities` finished in code, and the rows outlived their
violation.

The gate does not notice. `cmake/check_layering.py` checks stale rows only for the
`rank`/`detail`/`shim-use` rules (which carry a file and an include). For `core-detail-count`
it checks one direction — a module above its row fails, a module without a row fails — but a
row whose module has no includes at all is invisible:

```python
for module, count in sorted(core_detail.items()):
    row = count_rows.get(module)
    if row is None: ...            # include without a row
    elif count > int(row["line"]): ...   # grew above the row
# nothing visits a row whose module is absent from core_detail
```

Consequences in the current tree:

- The baseline permits 73 includes that no longer exist; a future include in any of those 16
  modules passes silently against a stale ceiling, so the shrink-only rule protects nothing.
- `docs/agents/architecture-rules.md` states the baseline "holds only `core/detail` ceilings
  (73 includes in 16 modules)", which is no longer true of the tree.
- The only thing that will ever fail is the 2027-03-31 deadline, and it will fail as one
  opaque error per row instead of "this row is already dead".
- A duplicate `core-detail-count` row for one module is silently shadowed, because
  `count_rows[module] = row` keeps the last one.

## What Changes

- **Make a zero-count row a failure in `cmake/check_layering.py`.** After the per-module count
  loop, every `core-detail-count` row whose module does not appear in `core_detail` fails as
  stale with the same wording the rank baseline already uses: "stale row, the violation no
  longer exists … (delete the row)". The rule becomes symmetric: a row without an include and
  an include without a row both fail.
- **Reject duplicate `core-detail-count` rows.** A second row for the same module fails
  instead of silently overwriting the first.
- **Delete the 16 rows** from `cmake/layering-baseline.tsv`; the file keeps only its header.
- **Update the spec** `quality/module-layering`: the `core detail is baselined` scenario says
  the check "fails only if the count grows", which contradicts the new stale rule. Replace it,
  add a stale scenario and a duplicate-row scenario, and add an end-state scenario "the
  baseline holds no rows" next to the historical `layering-contracts` one.
- **Update the records:** `docs/agents/quality-gates.md` (the stale rule now covers count
  rows), `docs/agents/architecture-rules.md` (a new dated refinement-log entry; the 2026-12-10
  entry stays as history), ADR 0015 (dated amendment), `TODO.md`
  (`promote-core-shared-utilities` done), `CHANGELOG.md`.

Non-goals: changing the rank, foreign-`detail` or shim rules; touching other baseline files or
their deadlines; cleaning the remaining stale `TODO.md` items (a separate change).

## Capabilities

### Modified Capabilities

- `quality/module-layering`: a `core-detail-count` row is valid only while its module still
  includes `nexigen/core/detail/`, at most one row per module, and the baseline's recorded end
  state is "no rows".

## Impact

- **Code:** `cmake/check_layering.py` (one loop plus duplicate detection and a docstring line),
  `tests/quality/layering_gate_test.py` (scenario tests).
- **Data:** `cmake/layering-baseline.tsv` loses 16 rows and becomes header-only.
- **Docs:** the spec, `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`,
  ADR 0015, `TODO.md`, `CHANGELOG.md`.
- **Gates:** `nexigen_layering_gate` and `nexigen_layering_gate_selftest` must stay green; the
  gate becomes strictly stronger.
- **Performance / latency / memory / APIs:** none.
