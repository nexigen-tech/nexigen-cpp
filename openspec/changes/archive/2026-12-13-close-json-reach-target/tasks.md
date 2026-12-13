# Tasks

## 1. The budget row

- [x] 1.1 In `quality/build-budget.tsv`, set the `json_reach_share` date from `2028-06-30` to `-`, keeping the ceiling `10.4` and the target `10.9`. Verify the row reads `json_reach_share<TAB>10.4<TAB>10.9<TAB>-`.
- [x] 1.2 Delete the three-line comment above the row that says the date cannot move, since the target is met. Verify the file still has the `# metric<TAB>value<TAB>target<TAB>target_date` header and `python3 cmake/check_build_budget.py --root .` exits 0 with `json reach 10.4%`.

## 2. Verify the enforcement survives

- [x] 2.1 Copy the budget file to a temporary path with the ceiling set to `10.5` and run the check against it. Verify it fails with "is below the recorded ceiling", proving the shrink-only rule still bites. Then set the ceiling to `10.3` on another copy and verify it fails with "exceeds the recorded ceiling", proving the hard ceiling still bites.
- [x] 2.2 Copy the budget file to a temporary path with the date set to `2027-01-01` and run with `--today 2026-12-13`. Verify it exits 0, proving the target is met rather than deferred.
- [x] 2.3 Run `python3 cmake/check_build_budget.py --root . --self-test` and `python3 cmake/check_ratchet.py --root .`. Verify both pass (the self-test covers the dated-target branch; the ratchet still accepts 50 gates).

## 3. The written record

- [x] 3.1 In `CHANGELOG.md`, rewrite the `close-hygiene` "One baseline horizon" bullet: both JSON rows drop their dates because 17/17 and 10.4 % ≤ 10.9 % are met, and note that the earlier deferral reason misread the metric direction. Verify no sentence in the bullet claims the gate would fail.
- [x] 3.2 In `docs/agents/quality-gates.md`, update the `json_reach_share` and `json_direct_carriers` descriptions: measured value, met target, no date. Verify both no longer say "by 2028-06-30".
- [x] 3.3 In `TODO.md`, replace the "Parser program closed with a dated deferral (2026-12-13)" bullet with the measured fact: the 10.9 % target is met at 10.4 %, the row carries no date, and the remaining parser work stays optional. Verify the optional bullet below it is unchanged.

## 4. Close out

- [x] 4.1 Run `grep -rn '2028-06-30' quality/ docs/agents/ docs/adr/ TODO.md CHANGELOG.md`. Verify only two historical records remain: ADR 0032's post-wave-1 projection in `docs/adr/` and the wave-1 changelog entry; no current-state document mentions the date.
- [x] 4.2 Run `scripts/run-quality-gates.sh`. Verify it is green.
- [x] 4.3 Run `openspec validate close-json-reach-target`, archive the change with `openspec archive close-json-reach-target`, and verify `openspec list` is empty.
