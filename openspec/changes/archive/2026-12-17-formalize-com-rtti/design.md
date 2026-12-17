# Design

## Context

See `proposal.md` — Why. Facts at the start of this change (2026-12-17, clean tree at
`dd6714b`):

- `cmake/Optimizations.cmake` currently adds `-fno-exceptions` and `-fno-rtti` to every
  target's interface options, then when `NEXIGEN_ENABLE_COM` is ON adds `-frtti`. COM build
  compile commands therefore contain both flags (`-fno-rtti ... -frtti`, with `-frtti` last),
  while COM-free commands contain `-fno-rtti`; two standalone test targets
  (`nexigen_core_mandate_standalone_tests`, and `nexigen_app_policy_hooks_without_support_negative`
  in COM configs) bypass `nexigen_options` and have neither flag.
- The COM-wide `-frtti` was introduced by `close-full-test-matrix` (`dd6714b`) after the
  full eight-cell run exposed mixed-RTTI/vtable ABI failures in `asan-com` (28 tests:
  `std::shared_ptr` control blocks, `condition_variable_any`, `EdsDictionary`); the design
  records that `cmake/Optimizations.cmake` now enables `-frtti` consistently for every project
  target when `NEXIGEN_ENABLE_COM=ON`, COM-free remains `-fno-rtti`, and production code still
  uses no RTTI. `docs/project-brief.md` §1/§4 already contains that wording.
- Stale/absent policy surfaces: `docs/architecture.md` principles and §7 say global
  `-fno-exceptions -fno-rtti` and §4.2 says the `com` module locally enables RTTI while the
  rest of the project is `-fno-rtti`; `openspec/config.yaml` mandate 2 still says "Global
  `-fno-exceptions` and `-fno-rtti` flags are enforced in CMake"; `docs/project-overview.md`
  and `docs/project-overview-rus.md` state `-fno-rtti` without the COM exception; `README.md`
  build snippets do not explain the COM mode. There is no `docs/adr/` entry for the policy and
  no row in `docs/agents/architecture-rules.md`.
- Redundant/legacy overrides: `src/com/CMakeLists.txt` adds
  `target_compile_options(static-lib-cxx INTERFACE -frtti)`; `tools/nexigen-canview/CMakeLists.txt`
  sets model/source `-frtti` and includes `model/rtti_anchor.cpp` (an unused helper that forces
  `typeid(SnapshotSource)`); `tools/nexigen-videoview/CMakeLists.txt` sets model/source
  `-frtti`; `tests/CMakeLists.txt` sets source `-frtti` on
  `tests/contracts/payload_golden_test.cpp` (comment says it follows inherited `-fno-rtti`;
  now inherited COM mode is already `-frtti`). `nexigen_com_message_negative_compile` passes
  `-frtti` directly on a standalone compiler command line, outside CMake target options.
- Required production-scan baseline: `grep` of tracked C++ sources outside tests finds
  `typeid`/`<typeinfo>` only in `tools/nexigen-canview/model/rtti_anchor.cpp` (to be deleted)
  and `dynamic_cast` nowhere; tests intentionally use `typeid` in
  `tests/contracts/payload_golden_test.cpp` for the iceoryx2 ABI pin and in the standalone COM
  negative probe. `tests/quality/fixtures/configure-baseline-com.tsv` currently contains one
  `-frtti` row (`nexigen_videoview_model STATIC_LIBRARY COMPILE_OPTIONS -frtti`);
  `check_configure_baseline.py` ignores `nexigen_options` options/definitions, so it does not
  observe the global mode. Current facts: 19 modules, 616 headers (567/49), 247 `src/` `.cpp`,
  capabilities 196, requirements 1501, scenarios 4277, ADRs 46, archived_changes 314.

## Goals / Non-Goals

**Goals:**

- Formalize the COM build-mode RTTI exception in ADR 0048 and make every active authority agree:
  `openspec/config.yaml`, `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview*.md`, `README.md`, `docs/agents/architecture-rules.md` and
  `docs/agents/quality-gates.md`.
- Make `cmake/Optimizations.cmake` the single explicit source of the RTTI flag: COM-free
  `-fno-rtti`, COM-enabled `-frtti`, with `-fno-exceptions` always; remove redundant per-target
  and per-source overrides and the obsolete canview anchor; keep production code RTTI-free.
- Add mechanical enforcement: `cmake/check_rtti_policy.py` scans production directories for
  forbidden RTTI constructs and verifies every project compile command carries the expected
  mode flag; cover it with fast selftests/scenario tests, CTest entries, hooks/gates, CI static
  step and traceability.
- Prove the cleanup with targeted tests and a recorded full eight-cell matrix run; refresh facts
  after archive with no header/module/edge/target/behavior growth.

**Non-Goals:**

- No runtime behavior, hot-path, latency, memory, serialization or public API change; no new
  module, target, rank, link edge or public header.
- No localization of RTTI into `com`/boundary TUs, no fork/patch of iceoryx2, no CMake
  package-export redesign: localization is rejected in ADR 0048 because mixed RTTI/ODR across
  one binary is unsafe (already observed as UBSan ABI failures).
- No changes to dated historical analyses (`docs/code-analysis-2026-11-03.md`,
  `docs/project-analysis.md`), `html/`, or module prose that describes a module as internally
  RTTI-free (for example metrics/chrono type erasure); "RTTI-free module design" remains true
  in both build modes—only the build-flag policy and production-use ban are synchronized.
- No retry/filter/threshold changes in the matrix, coverage, latency, header-cost or ratchet
  files; no workflow parallelism changes (`CMAKE_BUILD_PARALLEL_LEVEL` stays "2").

## Decisions

### D1. Formalize build-wide COM RTTI; reject localization (ADR 0048)

- Decision: `-fno-exceptions` is always global. `NEXIGEN_ENABLE_COM=OFF` uses `-fno-rtti` for
  every project target. `NEXIGEN_ENABLE_COM=ON` uses `-frtti` for every project target through
  `nexigen_options` (single mode per linked binary). Production sources under `include/`,
  `src/`, `tools/`, `examples/` and `benchmarks/` never use `typeid`, `dynamic_cast`,
  `<typeinfo>`, `std::type_info`, `std::bad_cast` or `std::bad_typeid`; tests may use `typeid`
  only for explicit ABI pins/negative probes and inherit the build-mode flag.
- Rationale: iceoryx2 public C++ headers require `typeid`; libstdc++ inline/vtable/typeinfo
  symbols (`std::shared_ptr` control blocks, `condition_variable_any`, polymorphic tool types)
  are shared across TUs of one binary, and mixing `-fno-rtti`/`-frtti` produced real UBSan
  failures (`asan-com`, 28 tests) in `close-full-test-matrix`. Localizing RTTI would require
  isolating every iceoryx2 header behind non-template compiled boundaries with hidden
  visibility and proving no RTTI-sensitive standard type crosses, plus handling tools/tests
  linking `com`; that is not a safe small change. The exception is therefore a build-mode
  contract, documented once and enforced mechanically.
- ADR `docs/adr/0048-com-rtti-mode.md` records: status Accepted, date 2026-12-17, scope
  CMake/options/tools/tests/docs/specs, context, decision, rejected alternatives (localize only
  `com`/boundary TUs; third-party patch/fork hiding `typeid`; per-target flags), consequences
  (COM-free strict ban; COM-wide RTTI remains but production constructs banned and checked;
  no performance/memory expectations changed; revisit condition if iceoryx2 drops `typeid` or
  a declared isolation boundary is designed), and verification evidence from this change.

### D2. Single CMake source of truth and cleanup of redundant overrides

- `cmake/Optimizations.cmake`:
  - always apply `-fno-exceptions` to `${target_name}` INTERFACE (GNU/Clang branch);
  - replace the current two entries with one explicit mode branch:
    `if(NEXIGEN_ENABLE_COM) target_compile_options(${target_name} INTERFACE -frtti)` with
    comment "COM-wide RTTI mode (ADR 0048): iceoryx2 headers require typeid and all TUs must
    share one RTTI/ABI mode; production code still never uses RTTI constructs"; `else()`
    `target_compile_options(${target_name} INTERFACE -fno-rtti)` with comment "COM-free strict
    no-RTTI mode (ADR 0048)";
  - leave optimization/LTO checks unchanged.
- Remove redundant overrides:
  - `src/com/CMakeLists.txt`: delete `target_compile_options(static-lib-cxx INTERFACE -frtti)`
    (do not mutate the third-party iceoryx2 target; the shared `nexigen_options` target already
    applies the COM RTTI mode to every project target, and installed consumers use their own
    defaults).
  - `tools/nexigen-canview/CMakeLists.txt`: delete model `-frtti` and source-level property,
    delete `model/rtti_anchor.cpp` from `NEXIGEN_CANVIEW_MODEL_SOURCES` and delete the file
    (the global COM flag now keeps `SnapshotSource`'s polymorphic typeinfo consistent, so the
    anchor is obsolete); update the nearby comment to cite ADR 0048.
  - `tools/nexigen-videoview/CMakeLists.txt`: delete model `-frtti` and source-level property;
    update comment to cite ADR 0048.
  - `tests/CMakeLists.txt`: remove source-level `-frtti` from `payload_golden_test.cpp` and
    update its comment (COM build inherits `-frtti` from `nexigen_options`). Keep the explicit
    `-frtti` in the standalone `nexigen_com_message_negative_compile` command because it is a
    direct compiler invocation, not a CMake target, and document that exemption in the design
    and task evidence.
  - Attach `nexigen_options` (via `target_link_libraries(... PRIVATE nexigen_options)`) to
    standalone test targets that currently bypass the shared options target:
    `nexigen_core_mandate_standalone_tests`, and
    `nexigen_app_policy_hooks_without_support_negative` (in its COM-gated block) so every
    project compile command receives the mode flag. Verify `nexigen_core_mandate_standalone_tests`
    and the negative probe still compile/fail as intended. Also attach `nexigen_options` to
    `nexigen_mcap_bench_impl` in `benchmarks/recorder/CMakeLists.txt` (it bypassed the shared
    options in opt-in storage-benchmark configures) and keep MCAP's required `-fexceptions`
    last through an ordered `mcap_bench_exceptions` interface helper; otherwise the
    compile-command mode check fails on `benchmarks/recorder/mcap_*.cpp` when
    `NEXIGEN_BUILD_STORAGE_BENCHMARKS=ON`.
- Budget consequence: deleting `tools/nexigen-canview/model/rtti_anchor.cpp` removes one `tools/`
  translation unit, so the reference `header_ratio` rises 1.481 → 1.485 (measured 1.4843; public
  headers unchanged) and `quality/build-budget.tsv` records that ceiling in the same change.
- Fixture update: removing `nexigen_videoview_model`'s target `-frtti` changes the COM configure
  baseline dump; regenerate `tests/quality/fixtures/configure-baseline-com.tsv` with
  `-DNEXIGEN_CONFIGURE_BASELINE=...` (COM configure) and verify the nocom fixture does not
  change and `nexigen_configure_equivalence` passes in both modes. Do not widen
  `check_configure_baseline.py`'s ignored-row set for this change.

### D3. Mechanical guard: source scan + compile-command mode check

- New `cmake/check_rtti_policy.py` (Python 3, stdlib only) with CLI:
  `[--root DIR] [--compile-commands PATH] [--expect-rtti ON|OFF] [--self-test]`.
  - **Source scan** (always in default mode; no `--compile-commands` needed): collect tracked
    C++ sources via `git ls-files -z --cached --others --exclude-standard` under production
    roots `include/`, `src/`, `tools/`, `examples/`, `benchmarks/` (when git is unavailable,
    walk those directories; always skip `build*/`, `.git/`, `_deps/`, `third_party/`,
    `external/`, `tests/`). Strip comments and string/char/raw literals while preserving line
    numbers (same approach as `cmake/check_result_value.py`), then reject tokens/patterns:
    `\btypeid\b`, `\bdynamic_cast\b`, `\btype_info\b` (covers `std::type_info`),
    `\bbad_cast\b`, `\bbad_typeid\b`, and `#include <typeinfo>`/`"typeinfo"` (the literal
    stripper runs after include scanning or include pattern is matched on comment-stripped
    lines so strings/comments are ignored). A line containing `// NX_ALLOW_RTTI` followed by a
    non-empty reason is exempt from the scan (opt-out is visible in review; current tree has
    zero production findings after deleting `rtti_anchor.cpp`). Errors print
    `path:line: forbidden RTTI construct: <detail>` and exit 1; clean prints
    `rtti-policy: production sources are RTTI-free (N file(s))`.
  - **Compile-command mode check** (`--compile-commands PATH --expect-rtti ON|OFF`): read JSON
    array of `compile_commands.json` entries (`arguments` or `command`); filter entries whose
    `file` path (resolved against entry `directory` if relative) lies under the source tree
    root and whose path relative to root starts with `include/`, `src/`, `tests/`, `tools/`,
    `examples/` or `benchmarks/` (this excludes `build*/_deps`, third-party, system files);
    require at least one entry. Parse flags as shell tokens; for `ON` require `-frtti` and
    reject `-fno-rtti`; for `OFF` require `-fno-rtti` and reject `-frtti`. Any violation prints
    `file: expected <flag>, got <flags>` (and names both flags when both are present) and exits
    1; clean prints the checked TU count and expected mode. Missing/invalid compile_commands
    JSON or `--expect-rtti` without `--compile-commands` exits 2 with usage error.
  - `--self-test`: fixture cases for every forbidden token, include form, comment/string/raw
    literal invisibility, `// NX_ALLOW_RTTI` opt-out, production-root filtering vs `tests/`
    exclusion, compile-command ON/OFF success, wrong flag, both flags, missing flag, empty
    project set, bad JSON, and path filtering of `_deps`/build entries; exits 0 on pass.
- Add `tests/quality/rtti_gate_test.py` (unittest, no compiler/build tree required): synthetic
  temp roots for source scan and synthetic compile_commands JSON for mode check (calls the
  script's functions/CLI), covering the same failure/success matrix plus CLI exit codes and
  output naming path/line/flags. Keep function complexity moderate (CCN ≤ 15 applies to C++
  only; still keep helpers small).
- Wiring:
  - `tests/CMakeLists.txt` inside `if(NEXIGEN_COMPLEXITY_PYTHON)`:
    `nexigen_rtti_gate` runs `cmake/check_rtti_policy.py --root ${PROJECT_SOURCE_DIR}
    --compile-commands ${CMAKE_BINARY_DIR}/compile_commands.json --expect-rtti
    ${NEXIGEN_ENABLE_COM}` (`LABELS "quality"`, `TIMEOUT 300`); `nexigen_rtti_gate_selftest`
    runs `tests/quality/rtti_gate_test.py` (`LABELS "quality"`, `TIMEOUT 300`); add
    Python-absent skipped fallback entries (`SKIP_RETURN_CODE 77`) in the else block.
  - `scripts/run-quality-gates.sh`: add `check_rtti_policy` to the `for gate in ...` list
    (runs source scan with default `--root .`; mode check needs a configured tree and stays in
    CTest/CI build).
  - `.github/workflows/ci.yml`: add a static step in the coverage job's static checks
    `python3 cmake/check_rtti_policy.py --root .` beside `check_result_value`/`check_naming`
    (and its `--self-test` if matching lint selftests; no parallelism changes). The mode check
    runs via CTest in every CI build-test/COM/coverage matrix cell.
  - `quality/traceability.tsv`: add `nexigen_rtti_gate,nexigen_rtti_gate_selftest` to the
    `quality/definition-of-done` row and mention the RTTI policy/gate in the note.
  - `docs/agents/quality-gates.md`: add table row "RTTI policy (production sources + compile
    mode)" -> `cmake/check_rtti_policy.py`; add a short section describing the source rules,
    `// NX_ALLOW_RTTI` opt-out, tests exclusion, compile-command mode check (COM-free
    `-fno-rtti`, COM `-frtti`), hooks/CTest/CI wiring and the configure-equivalence relation.

### D4. Documentation, OpenSpec config and architecture rule synchronization

- `openspec/config.yaml` mandate 2: replace "No Exceptions & No RTTI: Global `-fno-exceptions`
  and `-fno-rtti` flags are enforced in CMake. Never use try/catch/throw, dynamic_cast, or
  typeid. ..." with wording that keeps `-fno-exceptions` global, says RTTI follows the build
  mode (COM-free `-fno-rtti`; `NEXIGEN_ENABLE_COM=ON` `-frtti` build-wide per ADR 0048 because
  iceoryx2 headers use `typeid` and mixed modes break ABI), and still bans `try/catch/throw`,
  `dynamic_cast`, `typeid` and `<typeinfo>` in production code (enforced by
  `cmake/check_rtti_policy.py`); keep `JSON_NOEXCEPTION=1` guidance.
- `docs/architecture.md`: update principles bullet ("Ошибки без исключений": `-fno-exceptions`
  global; COM-free `-fno-rtti`, COM-on `-frtti` per ADR 0048; production RTTI constructs
  forbidden/gated), §4.2 `com` "Особенности" (replace local-RTTI claim with COM-wide mode
  explanation and iceoryx2/ABI reason), and §7 "Ошибки и сериализация" bullet (exceptions
  banned; RTTI mode is build-wide; production code avoids RTTI). Do not change the Mermaid
  module graph (no module/edge changes).
- `docs/agents/architecture-rules.md`: add rule 4.5 `[now]` under section 4 (or equivalent
  adjacent row): "RTTI/exception mode is build-mode-wide, never target/source-local:
  COM-free `-fno-exceptions -fno-rtti`; COM-on `-fno-exceptions -frtti` through
  `nexigen_options` (ADR 0048). Production sources in `include/`, `src/`, `tools/`,
  `examples/`, `benchmarks/` contain no `typeid`, `dynamic_cast`, `<typeinfo>` or
  `std::type_info`; tests may opt in only for ABI pins. `cmake/check_rtti_policy.py`; prevents
  a silent return to mixed RTTI/ABI." Add a Refinement log line dated 2026-12-17 describing
  the formalization and new gate; update the rules index/authority sentence if needed.
- `docs/project-brief.md`: cite ADR 0048 and `check_rtti_policy.py` in §1/§4, preserving the
  existing COM-wide wording; `docs/project-overview.md` and `docs/project-overview-rus.md`:
  qualify platform `-fno-rtti` with the COM-free / COM-on mode; `README.md`: add a short note
  in the build/test section near the GCC matrix explaining COM-free `-fno-rtti` and COM-on
  `-frtti` (ADR 0048) and that production code stays RTTI-free; no need to rewrite every
  module summary that describes RTTI-free design.
- Update `design.md` "Recorded evidence" at apply with tested revision, host, commands, per-cell
  matrix results and docs/gate check results; update `CHANGELOG.md` with a new Unreleased entry.

### D5. Verification, facts, archive

- Targeted verification before the big run: bash syntax for scripts; `python3
  cmake/check_rtti_policy.py --root .` and `--self-test`; `python3 -m unittest
  tests/quality/rtti_gate_test.py`; `nexigen_rtti_gate` CTest in a COM-free and a COM
  configure (or via full matrix); `nexigen_configure_equivalence` in both modes; canview/
  videoview/contracts/app compile-surface/negative/packaging-smoke tests in COM and COM-free
  as applicable; static gate ladder `scripts/run-quality-gates.sh` plus architecture docs,
  traceability, vocabulary, ratchet.
- Required full verification task: compile and pass 100% of unit/integration/CLI tests under
  Debug, Release (`-O3 -march=native -flto` with latency gates), TSan
  (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`, including
  COM and COM-free configurations, via `scripts/run-test-matrix.sh -j 64` on the final tree
  (all eight cells, sequential, no concurrent heavy jobs). Record tested revision
  (`HEAD` + applied change), date/host, command, exact environment (`NEXIGEN_ICEORYX2_SOURCE_DIR`
  if set), per-cell totals/skips/wall times, zero failures and eight `PASS` in `design.md` and
  `CHANGELOG.md`. If a cell fails, diagnose/fix root cause; no retry/filter/threshold change.
- Facts/archive: spec delta adds one requirement + five scenarios, ADR 0048 adds one ADR and
  the archive adds one directory — after archive expect `requirements 1501 -> 1502`,
  `scenarios 4277 -> 4282`, `adrs 46 -> 47`, `archived_changes 314 -> 315`; headers/modules/
  edges/targets/source_cpp/public surface unchanged. Run `check_architecture_docs.py --root .
  --write`, verify only facts cells change, run `--write` again and check mode; archive change
  and verify `openspec validate --archived` shows `formalize-com-rtti` valid (frozen older
  incomplete archive entries remain untouched).

## Risks / Trade-offs

- **Removing local `-frtti` and `rtti_anchor.cpp` could surface a weak typeinfo/vtable link
  issue in a viewer/contract test.** → The global COM `-frtti` applies to every project target
  via `nexigen_options`; verify compile commands with `check_rtti_policy.py --compile-commands`
  and run canview/videoview/contracts tests plus the full matrix before claiming closure.
- **Source scan false positives from comments/literals or legitimate future RTTI usage.** →
  Strip comments/string/raw literals, report exact line, exclude tests only, provide
  `// NX_ALLOW_RTTI` per-line opt-out with reason; self-tests cover each construct and
  comment/literal/allow cases.
- **Compile-mode test misses targets that don't inherit `nexigen_options`.** → Attach
  `nexigen_options` to the two observed standalone test targets, filter project source roots
  only (exclude build/`_deps`), require a positive entry count, and fail naming file/flags on
  any mismatch; CTest runs it in both COM and COM-free modes.
- **Configure baseline fixture churn from removing viewer `-frtti`.** → Regenerate the COM
  fixture from a canonical COM configure and verify the nocom fixture is unchanged; do not
  loosen `check_configure_baseline.py`.
- **Scope creep into localization or iceoryx2 modification.** → ADR explicitly rejects
  localization for ABI/ODR reasons and records the revisit condition; this change only
  formalizes the existing build-mode decision and removes redundant overrides.
- **Full matrix takes ~39 minutes and must not overlap other heavy work.** → Run sequentially
  on a quiet host with `-j 64`, reuse `NEXIGEN_ICEORYX2_SOURCE_DIR` as recorded; do not commit
  logs/summary.

## Verification

- `python3 cmake/check_rtti_policy.py --root .` clean; `--self-test` and
  `tests/quality/rtti_gate_test.py` pass; `nexigen_rtti_gate` passes in both COM-free and COM
  configured trees, proving every project TU carries `-fno-rtti` or `-frtti` as expected and
  production sources contain no forbidden RTTI constructs.
- `nexigen_configure_equivalence` passes in both COM modes with updated fixture;
  `tests/packaging/smoke_test.sh` COM/COM-free and targeted canview/videoview/contracts/app
  tests pass.
- Full sequential matrix `scripts/run-test-matrix.sh -j 64`: eight cells `PASS`, zero failed
  tests, all skips recorded, evidence in `design.md`/`CHANGELOG.md`.
- Static gates `scripts/run-quality-gates.sh`, architecture docs, traceability, vocabulary,
  ratchet green; `openspec validate formalize-com-rtti --strict`; `graphify update .`; after
  archive `check_architecture_docs.py --write` idempotent and facts show requirements
  1501 -> 1502, scenarios 4277 -> 4282, adrs 46 -> 47, archived_changes 314 -> 315 with no
  header/module/edge/target change.

## Recorded evidence

Targeted verification (2026-12-17, host `v86e9-algo`, clean `HEAD`
`dd6714bd9d849ea006bc58c93ff10957c2497589` plus the applied change working tree):

- `python3 cmake/check_rtti_policy.py --root .` — clean, 1166 production files RTTI-free;
  `--self-test` — ok; `python3 -m unittest tests/quality/rtti_gate_test.py` — 18 tests OK.
- Fresh COM-free (Debug) and COM (Debug with canview/videoview/storage benchmarks enabled,
  `FETCHCONTENT_SOURCE_DIR_*` pointing at the local dependency sources) configure trees:
  `nexigen_rtti_gate` passed in both (`351` project TUs checked with `-fno-rtti` in COM-free;
  `594` project TUs checked with `-frtti` in COM), `nexigen_rtti_gate_selftest` passed in
  both, and `nexigen_configure_equivalence` passed in both. The nocom configure fixture was
  unchanged; the regenerated COM fixture differs from the committed file only in the
  `nexigen_options` RTTI option (`-fno-rtti` -> `-frtti`) and the removed
  `nexigen_videoview_model` `-frtti` compile option row.
- Targeted CTest: COM-free 11 tests passed with the expected `nexigen_install_surface_test`
  skip (core mandate standalone, app, telemetry-core probes/negative link, configure
  equivalence, RTTI gate/selftest, contracts); COM 28 tests all passed (same set plus
  canview, videoview, app compile-surface/link/negative probes, synchro, and the
  `nexigen_com_message_negative_compile` direct-compiler probe).
- Hosted packaging smoke `tests/packaging/smoke_test.sh` passed in both COM-free and COM
  builds (installed public headers compile standalone, consumer links and runs).
- `scripts/run-quality-gates.sh` green including `check_rtti_policy`; `check_build_budget`
  records the expected `header_ratio` 1.485 (measured 1.4843 after deleting the obsolete
  `tools/nexigen-canview/model/rtti_anchor.cpp`, 567 public headers / 382 cpp).
- Only explicit standalone `-frtti` left in the build tree is the direct compiler argument
  in `nexigen_com_message_negative_compile` (not a CMake target; outside `nexigen_options`).

Full eight-cell matrix (task 4.2), run on 2026-12-17 on `v86e9-algo` at `HEAD`
`dd6714b` plus the applied change working tree with
`NEXIGEN_ICEORYX2_SOURCE_DIR=$PWD/build-release-com/_deps/iceoryx2-src scripts/run-test-matrix.sh -j 64`.
All eight cells `PASS`, exit 0, zero failed tests, no omitted cell; total wall time
36 m 11 s (sum of cell wall times 2171 s). Per-cell results (configure/build/ctest wall
seconds; totals / passed / failed / skipped):

| Cell | Configure | Build | CTest | Wall | Total | Passed | Failed | Skipped |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| debug-nocom | 0.2 | 2.9 | 149.0 | 152 | 121 | 119 | 0 | 2 |
| debug-com | 0.3 | 48.3 | 270.9 | 320 | 225 | 224 | 0 | 1 |
| release-nocom | 0.3 | 3.2 | 94.8 | 98 | 121 | 119 | 0 | 2 |
| release-com | 0.4 | 58.8 | 262.1 | 321 | 225 | 224 | 0 | 1 |
| tsan-nocom | 0.3 | 4.2 | 197.9 | 202 | 121 | 119 | 0 | 2 |
| tsan-com | 0.4 | 81.8 | 515.4 | 598 | 225 | 224 | 0 | 1 |
| asan-nocom | 0.2 | 5.4 | 115.5 | 121 | 121 | 119 | 0 | 2 |
| asan-com | 0.3 | 65.5 | 293.3 | 359 | 225 | 224 | 0 | 1 |

Named skips: COM-free cells skip `can_vcan_smoke` and `nexigen_install_surface_test`;
COM cells skip `can_vcan_smoke`. No generated matrix logs or summary are committed.
