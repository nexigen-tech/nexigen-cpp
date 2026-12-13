# Tasks

## 1. Baseline the measurement

- [ ] 1.1 Read the last green tables from `build-coverage/validate-coverage.log` (non-COM) and `build-coverage-com/validate-coverage-com.log` (COM); if either is older than the last commit, re-run that tier first. Verify each scope has a measured value in every tree that enforces it.
- [ ] 1.2 Build the per-row table from `design.md` and confirm the minimum-over-trees rule: `tools` 91.4 (COM), `hw` non-COM 69.7 with a `.com` override at 84.7, `runtime` branch 90.1 (COM), `com` from the COM tree only. Verify no proposed floor exceeds a measured value.

## 2. Raise the module floors

- [ ] 2.1 Update the non-COM `coverage.module` rows: `chrono` 96.5, `logging` 96.5, `metrics` 96.4, `tracing` 95.4, `app` 96.9, `exec` 96.2, `hub` 97.1, `phm` 96.8, `recorder` 96.9, `canopen` 96.9, `com` 94.9, `tools` 91.4, `tools-hw` 38.6, `hw` 69.7. Verify each raised floor equals the measured minimum.
- [ ] 2.2 Collapse the achieved targets (`chrono`, `logging`, `metrics`, `tracing`, `app`, `exec`, `hub`, `phm`, `recorder`, `canopen`): target = new floor, date `-`. Verify `target >= floor` on every row.
- [ ] 2.3 Keep the future targets unchanged (`com` 97.0, `tools` 94.0, `tools-hw` 88.0, `hw` 88.0) with their dates and ADR references.

## 3. Raise the COM module and branch floors

- [ ] 3.1 Update the `coverage.module.com` rows: `app` 94.8 (keep target 96.7), `logging` 96.1, `metrics` 96.7, `tracing` 96.9, `exec` 95.6, `recorder` 96.7 (collapse targets), `hw` 84.7 (keep target 88.0).
- [ ] 3.2 Update the `coverage.branch` rows: `core` 89.0 (keep target 89.0, clear the date), `chrono` 86.2 (collapse), `com` 81.2 (keep 85.0), `canopen` 86.3 (collapse). Verify branch `runtime` stays 90.1.

## 4. Verify

- [ ] 4.1 Run `python3 cmake/check_ratchet.py --root .`. Verify 50 gates accepted and no row decreased.
- [ ] 4.2 Run `scripts/validate.sh --tier coverage --j 64`. Verify `TOTAL` 95.6 % and every module at or above its new floor.
- [ ] 4.3 Run `scripts/validate.sh --tier coverage-com --j 64`. Verify `TOTAL` 95.0 % and that `tools`, `hw`, `app`, `exec`, `logging`, `metrics`, `tracing`, `recorder` and branch `core`/`chrono`/`com`/`canopen` pass at the raised floors.
- [ ] 4.4 Check the file shape: every row has six fields, `target >= floor`, and a target above the floor carries a date. Verify with a one-line awk over `quality/ratchet.tsv`.

## 5. Close out

- [ ] 5.1 Add a `CHANGELOG.md` entry: the raised floors, the minimum-over-trees rule and the `tools` example, the collapsed targets, and the two measured aggregates.
- [ ] 5.2 Run `scripts/run-quality-gates.sh`. Verify it is green.
- [ ] 5.3 Run `graphify update .` and archive the change with `openspec archive raise-coverage-floors`. Verify `openspec list` is empty.
