# Tasks

## 0. Baseline and evidence inventory

- [x] 0.1 Confirm the current clean baseline (`HEAD aa93a6d4`): facts are 18
  modules, 534 headers (480 public + 54 detail), 276 `source_cpp`, 22 CLI,
  249 capabilities, 1 913 requirements, 5 880 scenarios, 135 ADRs and 427
  archived changes; `quality/release-bar.tsv` still contains the 2026-12-16
  `header-cost PASS 30 header(s): median 475 ms, p95 4078 ms` row; current
  `quality/header-cost.tsv` (2026-12-30) has 48 rows and
  `cmake/header-cost-sample.txt` has 48 headers; `TODO.md` lists the
  release-bar refresh as an open item and `docs/agents/quality-gates.md`
  calls the Dec-16 artifact stale.
- [x] 0.2 Add ADR `docs/adr/0137-release-bar-evidence-calibration.md`
  (Accepted, 2026-12-30) recording the fresh `release_bar.py --skip-heavy`
  refresh with configured `build-release-com`, the compiler-free
  gate/schema/sample-count calibration guard, the deliberate non-assertion of
  timing values/elapsed times/spread, rejected alternatives (leave stale
  report, commit a SKIP-only report, gate exact timings) and verification.
  Update `docs/adr/README.md`; add the ADR 0137 entries to `AGENTS.md`,
  `openspec/config.yaml` and `CHANGELOG.md`.

## 1. Refresh tracked release-bar evidence

- [x] 1.1 Ensure `build-release-com` is configured (and built as needed) for
  current `HEAD` with `compile_commands.json`; run
  `python3 cmake/release_bar.py --root . --skip-heavy` so the live
  `header-cost` gate measures all 48 sampled headers (default 1 warmup + 3
  measured rounds = 192 compiles). Do not change `cmake/release_bar.py` gate
  names/order, thresholds, verdict rules, hard bound or the header-cost
  protocol.
- [x] 1.2 Verify the regenerated `quality/release-bar.tsv` has the header plus
  12 rows in canonical order (`coverage`, `measurement`, `flake`,
  `static-depth`, `fuzzing`, `mutation`, `latency`, `traceability`, `safety`,
  `maintainability`, `header-cost`, `supply-chain`), zero FAIL verdicts, and
  a `header-cost PASS` row for `48 header(s)` with finite median/p95/worst
  spread below the 5 000 ms hard bound. Keep the actual measured values from
  the fresh run; do not hand-normalize timings.

## 2. Compiler-free release-bar calibration guard

- [x] 2.1 Extend `tests/quality/measurement_calibration_test.py` (keep it
  ≤500 lines, existing 3 `@scenario quality/header-cost#...` annotations and
  existing `nexigen_measurement_calibration_test` registration in both
  Python branches) with pure helpers that load `cmake/release_bar.py` by path
  and validate `quality/release-bar.tsv`: exact header, canonical 12 gate
  names in `gates(root, True)` order without invoking subprocesses, three
  columns per row, PASS/SKIP-only verdicts (no FAIL), exactly one PASS
  `header-cost` row whose detail matches
  `<N> header(s): median <x> ms, p95 <y> ms, worst spread <z>% on <header>`,
  and `N` equal to the current data-row count of
  `cmake/header-cost-sample.txt` (48). Validate only schema/count/finiteness,
  never timing magnitudes, spread threshold or elapsed times; invoke no
  compiler/build tree/subprocess.
- [x] 2.2 Add fixtures in the existing calibration test proving the current
  report passes and failures reject: stale `30 header(s): median 475 ms, p95
  4078 ms`, missing/extra/duplicate/reordered gate, malformed row, FAIL
  verdict, wrong sample count and malformed header-cost detail. Update the
  `quality/header-cost` spec delta requirement/scenario text to match the
  guard; keep requirement and scenario counts unchanged (3 scenarios).
- [x] 2.3 Update `docs/agents/quality-gates.md` to remove the stale
  Dec-16-artifact caveat and document the refreshed 2026-12-30 report and
  compiler-free calibration guard; update `TODO.md` to mark the release-bar
  item `[x]` with the refresh/ADR 0137 details, and update
  `tests/quality/quick_architecture_hygiene_test.py` for the remaining
  unchecked TODO count (2 → 1) and ADR 0137 reference. Refresh
  `quality/traceability-risk.tsv`/`quality/traceability.tsv` notes for
  `quality/header-cost` to current 48-header sample and release-bar
  calibration evidence.

## 3. Verification and records

- [x] 3.1 Run targeted checks sequentially: `python3
  tests/quality/measurement_calibration_test.py`, `python3
  cmake/release_bar.py --self-test`, `python3
  tests/quality/quick_architecture_hygiene_test.py`, `python3
  tests/quality/documentation_integrity_test.py`, `python3
  tests/quality/quality_gates_docs_gate_test.py`, `python3
  tests/quality/spec_consistency_test.py`, `python3
  cmake/check_docs_links.py --root .`, `python3
  cmake/check_quality_gates_docs.py --root .`, `python3
  cmake/check_architecture_docs.py --root .`, `python3
  cmake/check_ratchet.py --root .`, `python3
  cmake/gen_scenario_map.py --root . --check`, and strict OpenSpec
  validations (`openspec validate refresh-release-bar-evidence --strict`,
  `--specs --strict`, `--archived --strict`). Confirm no `include/` header is
  modified, so Doxygen comments (`/// @brief`, `@param`, `@return`,
  `@tparam`) need no updates; update them if any header is touched.
- [x] 3.2 Run `scripts/run-quality-gates.sh` and the required full unit test
  matrix sequentially with `-j 64`: Debug, Release (`-O3 -march=native -flto`
  with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`) and
  AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`) in COM and COM-free
  configurations (`scripts/run-test-matrix.sh -j 64`); verify zero failures,
  only pre-existing named skips, and unchanged release-bar thresholds. Since
  this is evidence/test/doc-only, also confirm no production header, source,
  target, public API, schema, budget or floor changed; refresh coverage
  evidence only if any counted source changes (none expected).
- [x] 3.3 Verify records/facts: ADRs 135 → 136, archived changes 427 → 428,
  all structural facts unchanged (18/534/480/54/276/22/249/1913/5880), and
  update generated facts/docs regions/summary and expected-facts closeout
  artifacts. Archive `refresh-release-bar-evidence` with exactly one ledger
  closeout wave for successor `refresh-release-bar-evidence`/date
  `2026-12-30`: 96 final snapshots (1 084 → 1 180 data rows, zero preflight,
  all successors resolving), run `graphify update .`, strict post-archive
  validations, final static gates and verify the committed worktree is clean.
