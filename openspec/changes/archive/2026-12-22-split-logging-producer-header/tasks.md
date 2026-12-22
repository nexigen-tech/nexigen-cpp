# Tasks

Header-organization, documentation and record changes only: no production
runtime logic, public API/namespace, CMake target, test removal/relaxation,
threshold/floor, coverage or scenario-map change. Heavy builds/tests/coverage/
matrix must run sequentially with `-j 64`; never run heavy jobs concurrently
(AGENTS.md).

## 0. Baseline

- [x] 0.1 Confirm clean baseline at `HEAD 20a226af` (after
  `scenario-traceability-soundness`, ADR 0087): 19 modules, 603 headers (549
  public + 54 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
  1 533 requirements, 4 381 scenarios, 86 ADRs, 370 archived changes; no other
  active changes; `include/nexigen/logging/producer.hpp` is 1 198 lines and
  `spam_shard_state.hpp` is 49 lines; `scripts/run-quality-gates.sh` green.
- [x] 0.2 Confirm `python3 cmake/check_architecture_docs.py --root .
  --show-facts` matches `expected-facts.tsv` `before` values and
  `--check-change-facts openspec/changes/split-logging-producer-header` passes.
  Record current public-surface 549/6, `header_ratio` 1.376, `json-free` 241,
  closure > 50 = 2, `public-surface.tsv` 6 rows, definitions-support 10,
  namespace exceptions 11.

## 1. Move anti-spam implementation into the state header

- [x] 1.1 Move the block at `include/nexigen/logging/producer.hpp` lines
  101–361 — anti-spam comment, `class SpamProtection`, free
  `to_string(const SpamProtection&)` and `message_hash(...)` — verbatim into
  `include/nexigen/logging/spam_shard_state.hpp` after `SpamShardState` in
  `namespace nexigen::logging::detail` per design D1/D2.
- [x] 1.2 Add `<string>`, `<cstring>` and
  `<nexigen/logging/spam_protection_config.hpp>` to `spam_shard_state.hpp`
  (keeping existing `<atomic>`/`<cstdint>`); keep `producer.hpp`'s
  `spam_shard_state.hpp` and `spam_protection_config.hpp` includes, remove
  only includes proven unused after the move, and update any comment pointing
  at the old location (`producer.hpp` SpamProtection references).
- [x] 1.3 Verify `wc -l`: `producer.hpp` < 1 000 (expected ~937),
  `spam_shard_state.hpp` expected ~310; `git diff` shows only the moved block
  plus include/comment adjustments; no symbol/signature/namespace change; no
  CMake file-set change (`src/logging/CMakeLists.txt` already lists both
  headers).

## 2. Gates, tests and measurements

- [x] 2.1 Run static gates sequentially: `python3 cmake/check_public_surface.py
  --root . --report` (549 public, 6 listed, `spam_shard_state.hpp` backed),
  `check_header_closure.py`, `check_json_free.py` (241),
  `check_layering.py`, `check_link_graph.py`, `check_detail_privacy.py`,
  `check_module_namespace.py`, `check_build_budget.py`,
  `check_ratchet.py`, `check_traceability.py`,
  `gen_scenario_map.py --root . --check` (1 472 / 4 381 = 33.60 %, 67 gates),
  `scripts/run-quality-gates.sh`. Fix only issues caused by the move; never
  add a public-surface row, raise a ceiling or weaken a gate.
- [x] 2.2 Run targeted logging tests in COM and COM-free builds
  (`nexigen_logging_tests`, `nexigen_logging_com_tests` and any logging suite
  containing `spam_protection_test.cpp`/`suppression_test.cpp`/
  `rotation_test.cpp`/`producer_test.cpp`); preserve test names/counts and
  assertions. Because installed headers change, run both canonical coverage
  tiers sequentially with `-j 64` and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`; all cells PASS, zero failures, existing
  named skips only; do not commit generated logs.
- [x] 2.3 Record final measurements (exact line counts, public header count,
  header ratio, closure/JSON-free results) for ADR 0088.

## 3. ADR, docs and archive

- [x] 3.1 Add `docs/adr/0088-logging-producer-header-split.md` (Accepted,
  2026-12-22) recording baseline/after line counts, host rationale, rejected
  alternatives (new public header, private detail header, `logger_core.hpp`,
  `spam_protection_config.hpp`, reason-only waiver) and verification. Add its
  row to `docs/adr/README.md` (area map and ADR index). If added before
  archive, rebase `expected-facts.tsv` `before` `adrs` 86 → 87 (after stays
  87).
- [x] 3.2 Append a dated refinement-log entry to
  `docs/agents/architecture-rules.md` for rule 7.2 (`producer.hpp` 1 198 →
  final line count, `spam_shard_state.hpp` host), add an Unreleased
  `CHANGELOG.md` entry, and update active docs only where they state the
  changed header-size fact. No spec delta; keep `.openspec.yaml`
  `skip_specs: true`.
- [x] 3.3 Archive closeout: run `graphify update .`; archive the change; refresh
  generated facts regions with `python3 cmake/check_architecture_docs.py
  --root . --write` twice (second clean); verify facts: 19 modules, 603
  headers (549 public + 54 detail), `source_cpp` 249, CLI tools 20,
  capabilities 198, requirements 1 533, scenarios 4 381, ADRs 86 → 87,
  archived changes 370 → 371; regenerate
  `docs/project-overview-rus.doc`; run `--check-change-facts` on the new
  archive and every predecessor archive carrying `expected-facts.tsv`; append
  same-commit `amendment.md` entries for `adrs: 87` and
  `archived_changes: 371` with exact `amendment.md` references where missing;
  verify `openspec validate --specs --strict` (198/0),
  `openspec validate --archived --strict`, `scripts/run-quality-gates.sh`,
  `openspec list` empty and clean `git status` after commit (or report
  uncommitted if no commit was requested).
