# Tasks

Run builds, tests, coverage tiers and matrix sequentially with `-j 64`; never
run heavy jobs in parallel (AGENTS.md). Tests, ratchet, ADR and docs only: no
production/header/source/tool/CMake target edits, no exclusions, no test
removal or floor lowering.

## 0. Baseline

- [x] 0.1 Capture the failing canonical coverage baseline on the current tree
  (19 modules, 608 headers, 253 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 565 requirements, 4 507 scenarios, 92 ADRs, 377 archived changes):
  non-COM `core` 97.1 % / branch 88.9 %, `logging` 96.1 %, `metrics` 95.9 %,
  `tracing` 94.3 %; COM additionally `sm` 94.5 %, `logging` 95.8 %,
  `metrics` 96.1 %, `tracing` 95.8 %; `quality/ratchet.tsv` floors unchanged.

## 1. Existing-suite coverage tests

- [x] 1.1 Add `settings_io` edge tests to `tests/core/core_test.cpp` (empty
  `parse_u64`, non-string sink diagnostic, missing `find_sink`, `sink_field`).
- [x] 1.2 Add malformed settings/legacy/capacity tests to
  `tests/logging/settings_test.cpp` (+ `main.cpp` registration) and JSON
  hostile-input/round-trip tests to
  `tests/metrics/metric_provider_test.cpp` and
  `tests/tracing/tracing_settings_test.cpp`.
- [x] 1.3 Add manifest/LSM JSON validation tests to `tests/sm/sm_test.cpp`.
- [x] 1.4 Run targeted existing suites in non-COM and COM builds; confirm all
  assertions pass and clang-format is clean.

## 2. Canonical coverage and ratchet

- [x] 2.1 Run `scripts/validate.sh --tier coverage --j 64` and confirm green:
  `core` 1 010 / 1 034 = 97.7 % (branch 547/612 = 89.4 %), `logging` 2 097 /
  2 153 = 97.4 %, `metrics` 3 213 / 3 324 = 96.7 %, `tracing` 2 092 / 2 182 =
  95.9 %; total 27 600 / 28 501 = 96.8 %.
- [x] 2.2 Run `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh --tier
  coverage-com --j 64` and confirm green: `core` 97.7 % / branch 89.4 %,
  `logging` 2 283 / 2 355 = 96.9 %, `metrics` 3 279 / 3 385 = 96.9 %,
  `tracing` 2 481 / 2 553 = 97.2 %, `sm` 1 328 / 1 362 = 97.5 %; total
  48 327 / 50 530 = 95.6 %.
- [x] 2.3 Raise only the nine measured rows in `quality/ratchet.tsv` to
  truncated tenths with `target = floor`, date `-`, ADR
  `0094-coverage-debt-wave4.md`; never lower a row; run
  `python3 cmake/check_ratchet.py --root .` and `--self-test`.

## 3. ADR, docs and archive closeout

- [x] 3.1 Add `docs/adr/0094-coverage-debt-wave4.md` (Accepted, 2026-12-23)
  and its row in `docs/adr/README.md`; update `quality/traceability.tsv`
  quality/coverage note, coverage sections of `docs/agents/quality-gates.md`,
  active architecture/overview stats, and `CHANGELOG.md`.
- [x] 3.2 Run sequential final static gates, `graphify update .`, archive the
  change (`skip_specs: true`), refresh generated facts regions twice and verify
  archive/`--check-change-facts` plus append-only amendments if required.

## 4. Final verification

- [x] 4.1 Re-run both canonical coverage tiers and targeted suites after
  floor/doc edits; run `scripts/run-quality-gates.sh`,
  `openspec validate --specs --strict`, `openspec validate --archived --strict`
  and `scripts/run-test-matrix.sh -j 64`; report any pre-existing flake or
  blocker explicitly.

See [amendment.md](amendment.md) for the append-only archived-facts correction recorded after successor archives raised the current tree facts.
