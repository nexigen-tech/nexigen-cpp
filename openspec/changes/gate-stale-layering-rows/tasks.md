# Tasks

## 1. The gate

- [ ] 1.1 In `cmake/check_layering.py`, after the per-module `core_detail` loop, add the stale branch: for every `count_rows` entry whose `core_detail.get(module, 0)` is 0, append `baseline:{n}: stale row, the violation no longer exists: {file} core-detail-count nexigen/core/detail (delete the row)`. Verify the message shape matches the rank-baseline message.
- [ ] 1.2 Reject duplicate `core-detail-count` rows where `count_rows` is filled: a second row for the same module appends `baseline:{n}: duplicate core-detail-count row for {module}` and is skipped. Verify the first row is not overwritten.
- [ ] 1.3 Extend the module docstring: a `core-detail-count` row is valid only while its module still includes `nexigen/core/detail/`, at most one row per module, and a row without includes fails as stale.

## 2. Scenario tests

- [ ] 2.1 Add `test_stale_core_detail_count_row_fails` to `tests/quality/layering_gate_test.py`: a `core-detail-count` row for a module with no include fails with "stale row, the violation no longer exists".
- [ ] 2.2 Add `test_duplicate_core_detail_count_rows_fail`: two rows for the same module fail with the duplicate message, even when one include matches the first row's count.
- [ ] 2.3 Verify the existing `test_core_detail_include_needs_a_count_row` and `test_core_detail_count_may_not_grow` still pass unchanged, proving a live row with a matching include is not reported stale.
- [ ] 2.4 Run `python3 tests/quality/layering_gate_test.py`. Verify all scenarios pass.

## 3. Delete the dead rows

- [ ] 3.1 Delete the 16 `core-detail-count` rows from `cmake/layering-baseline.tsv`, leaving only the header. Verify `git diff --stat` shows `-16` lines and `python3 cmake/check_layering.py` prints `0 baseline row(s), 0 core/detail include(s) in 0 module(s)`.
- [ ] 3.2 Prove the new branch bites on the real tree: append one `core-detail-count` row for `app` temporarily and run the gate. Verify it fails with the stale message, then revert the row.

## 4. The spec

- [ ] 4.1 Run `openspec validate gate-stale-layering-rows --strict`. Verify the delta applies to `quality/module-layering` and that both MODIFIED requirements resolve against the main spec.

## 5. The records

- [ ] 5.1 In `docs/agents/quality-gates.md`, extend the baseline paragraph: a `core-detail-count` row whose module no longer includes `nexigen/core/detail/` fails as stale, a duplicate row fails, and the baseline now holds no rows.
- [ ] 5.2 In `docs/agents/architecture-rules.md`, add a 2026-12-13 refinement-log entry: the 16 zero-count rows are deleted, the count rule is symmetric, and the baseline is header-only. Keep the 2026-12-10 entry as history.
- [ ] 5.3 Append a dated amendment to `docs/adr/0015-module-layering.md`: a `core-detail-count` row is valid only while the include exists; the baseline is empty; `promote-core-shared-utilities` is closed.
- [ ] 5.4 In `TODO.md`, mark `promote-core-shared-utilities` done with the numbers (16 rows, 73 allowed, 0 actual) and note that the gate now rejects a zero-count row. Leave the other follow-ups untouched.
- [ ] 5.5 Add a `CHANGELOG.md` section: the gate change, the 16 deleted rows, and the spec delta, with the verification numbers.

## 6. Close out

- [ ] 6.1 Run `scripts/run-quality-gates.sh` and `python3 cmake/check_ratchet.py --root .`. Verify both are green and the ratchet still accepts 50 gates.
- [ ] 6.2 Run `graphify update .` so the changed gate and test are in the graph. Verify `GRAPH_REPORT.md` names the current `HEAD`.
- [ ] 6.3 Archive the change with `openspec archive gate-stale-layering-rows` and verify `openspec list` is empty.
