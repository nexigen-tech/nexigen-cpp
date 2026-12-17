# Tasks

Build/test locally with `-j 64`; never run two heavy builds or test suites in parallel
(AGENTS.md). No retry masking, filters, lowered thresholds or workflow parallelism changes are
allowed. No files under `include/` change, so no Doxygen comments or `docs/architecture.md`
Mermaid path/edge changes are required; only the documented policy text and refreshed facts
region change in `docs/architecture.md`.

## 1. ADR and CMake single source of truth

- [x] 1.1 Write `docs/adr/0048-com-rtti-mode.md` (Accepted, 2026-12-17): context (iceoryx2
  public headers call `typeid`; `close-full-test-matrix`/`dd6714b` observed mixed-RTTI ABI
  failures in `asan-com` with `std::shared_ptr` control blocks, `condition_variable_any`,
  `EdsDictionary`), decision (global `-fno-exceptions`; COM-free `-fno-rtti`; COM-enabled
  `-frtti` for every project TU via `nexigen_options`; production code in `include/`, `src/`,
  `tools/`, `examples/`, `benchmarks/` never uses RTTI constructs; tests opt in only for ABI
  pins), rejected alternatives (localizing RTTI to `com`/boundary TUs — mixed ODR/vtable ABI
  unsafe; patching/forking iceoryx2; per-target flags), consequences, revisit condition and
  verification references. Ensure it names `cmake/check_rtti_policy.py` and the docs/spec
  synchronized by this change.
- [x] 1.2 Refactor `cmake/Optimizations.cmake` into one explicit mode branch: keep
  `-fno-exceptions` applied always (GNU|Clang); replace the current `-fno-rtti` + conditional
  `-frtti` pair with `if(NEXIGEN_ENABLE_COM) ... -frtti ... else() ... -fno-rtti ... endif()`
  and comments citing ADR 0048 (COM-wide RTTI because iceoryx2 `typeid`/single ABI mode;
  COM-free strict no-RTTI). Do not alter warnings, sanitizers, optimization or LTO logic.
- [x] 1.3 Remove redundant local RTTI overrides and the obsolete anchor:
  - `src/com/CMakeLists.txt`: delete `target_compile_options(static-lib-cxx INTERFACE -frtti)`
    (do not mutate the third-party iceoryx2 target; `nexigen_options` supplies the COM mode).
  - `tools/nexigen-canview/CMakeLists.txt`: delete model `-frtti` and the
    `set_source_files_properties(... "-frtti")` line; remove `model/rtti_anchor.cpp` from
    `NEXIGEN_CANVIEW_MODEL_SOURCES` and delete the file; update the comment to cite ADR 0048.
  - `tools/nexigen-videoview/CMakeLists.txt`: delete model `-frtti` and the source-level
    `-frtti` property; update the comment to cite ADR 0048.
  - `tests/CMakeLists.txt`: remove `COMPILE_OPTIONS "-frtti"` from
    `payload_golden_test.cpp` and update its comment (COM build inherits `-frtti`); keep the
    explicit `-frtti` in the standalone `nexigen_com_message_negative_compile` compiler command
    and note that it is a direct compiler invocation outside target options. Attach
    `nexigen_options` to standalone targets that bypass it (`nexigen_core_mandate_standalone_tests`,
    and `nexigen_app_policy_hooks_without_support_negative` in its COM-gated block) so every
    project compile command carries the expected mode flag.
- [x] 1.4 Regenerate `tests/quality/fixtures/configure-baseline-com.tsv` from a canonical COM
  configure (`cmake -DNEXIGEN_CONFIGURE_BASELINE=...`) for the removed
  `nexigen_videoview_model` `-frtti` row, verify the nocom fixture is unchanged (or regenerate
  only expected row if needed), and confirm `nexigen_configure_equivalence` passes in COM and
  COM-free modes. Do not loosen `cmake/check_configure_baseline.py`.

## 2. Mechanical RTTI policy gate and tests

- [x] 2.1 Implement `cmake/check_rtti_policy.py` (stdlib only) with CLI
  `[--root DIR] [--compile-commands PATH] [--expect-rtti ON|OFF] [--self-test]`:
  - default source scan: tracked/untracked C++ sources under production roots `include/`,
    `src/`, `tools/`, `examples/`, `benchmarks/` (skip `build*/`, `.git/`, `_deps/`,
    `third_party/`, `external/`, `tests/`), strip comments and string/char/raw literals while
    preserving lines, reject `typeid`, `dynamic_cast`, `type_info`, `bad_cast`, `bad_typeid`,
    and `#include <typeinfo>`/`"typeinfo"`; honor a per-line `// NX_ALLOW_RTTI` only with a
    non-empty reason; print `path:line: forbidden RTTI construct: ...` and exit 1, otherwise
    print the clean file count.
  - `--compile-commands PATH --expect-rtti ON|OFF`: parse `compile_commands.json`
    (`arguments` or shell `command`), filter project entries whose resolved file path is under
    `--root` and whose relative path starts with `include/`, `src/`, `tests/`, `tools/`,
    `examples/` or `benchmarks/` (exclude build/`_deps`/third-party), require at least one
    entry; for `ON` require `-frtti` present and `-fno-rtti` absent, for `OFF` require
    `-fno-rtti` present and `-frtti` absent; print file and flags on failure and exit 1; exit 2
    for missing/invalid JSON, bad `--expect-rtti` or `--expect-rtti` without
    `--compile-commands`.
  - `--self-test`: cover each forbidden source token/include, comment/raw/string literal
    invisibility, allow marker, production-vs-tests filtering, compile-command ON/OFF success,
    wrong/opposite/both flags, missing flag, empty project set, malformed JSON and
    `_deps`/build path filtering.
- [x] 2.2 Add `tests/quality/rtti_gate_test.py` (unittest) using temporary roots and synthetic
  `compile_commands.json` to verify source scan and mode check success/failure cases, path/line
  diagnostics, allow marker, tests exclusion and CLI exit codes. Register
  `nexigen_rtti_gate` (`cmake/check_rtti_policy.py --root ${PROJECT_SOURCE_DIR}
  --compile-commands ${CMAKE_BINARY_DIR}/compile_commands.json --expect-rtti
  ${NEXIGEN_ENABLE_COM}`) and `nexigen_rtti_gate_selftest` (`rtti_gate_test.py`) in
  `tests/CMakeLists.txt` inside the `if(NEXIGEN_COMPLEXITY_PYTHON)` quality block (`LABELS
  "quality"`, `TIMEOUT 300`), with the existing Python-absent skipped fallback entries
  (`SKIP_RETURN_CODE 77`). Add `check_rtti_policy` to `scripts/run-quality-gates.sh` (source
  scan default) and add `python3 cmake/check_rtti_policy.py --root .` to the CI static-gate
  steps in `.github/workflows/ci.yml` without changing CI parallelism. Add
  `nexigen_rtti_gate,nexigen_rtti_gate_selftest` to the `quality/definition-of-done` row/note
  in `quality/traceability.tsv`. Run `python3 cmake/check_rtti_policy.py --root .`,
  `--self-test`, `python3 -m unittest tests/quality/rtti_gate_test.py` and
  `python3 cmake/check_traceability.py --root .`; verify green (production scan must report
  zero findings after 1.3).

## 3. Synchronize architecture, config, overview and quality docs

- [x] 3.1 Update `openspec/config.yaml` mandate 2: `-fno-exceptions` stays global; RTTI follows
  the build mode (COM-free `-fno-rtti`; `NEXIGEN_ENABLE_COM=ON` sets `-frtti` for every TU per
  ADR 0048 because iceoryx2 headers use `typeid` and mixed modes break ABI); production code
  never uses `try/catch/throw`, `dynamic_cast`, `typeid` or `<typeinfo>` and
  `cmake/check_rtti_policy.py` enforces the production RTTI ban; keep `JSON_NOEXCEPTION=1`.
  Update `docs/architecture.md` principles bullet, §4.2 `com` "Особенности" (replace local
  RTTI claim with COM-wide mode/iceoryx2/ABI explanation) and §7 "Ошибки и сериализация"
  bullet; do not change the Mermaid diagram edges or module ranks.
- [x] 3.2 Add rule 4.5 `[now]` plus a 2026-12-17 Refinement log entry to
  `docs/agents/architecture-rules.md` stating build-mode-wide RTTI flags, no target/source
  overrides, production-source prohibition enforced by `cmake/check_rtti_policy.py`, tests
  opt-in rule and ADR 0048 reference. Update `docs/agents/quality-gates.md`: add the gate
  table row "RTTI policy (production sources + compile mode)" -> `cmake/check_rtti_policy.py`,
  add a short section describing source rules/`// NX_ALLOW_RTTI`/tests exclusion/compile-command
  mode check/hook+CTest+CI wiring, and update the configure-equivalence paragraph to mention
  the mode check (without changing what baseline rows are ignored).
- [x] 3.3 Update `docs/project-brief.md` §1/§4 to cite ADR 0048 and
  `cmake/check_rtti_policy.py` while keeping existing COM-wide/COM-free wording;
  `docs/project-overview.md` and `docs/project-overview-rus.md` to qualify platform
  `-fno-rtti` with COM-free vs COM-on mode; `README.md` build/test section with a short ADR
  0048 note (COM-free `-fno-exceptions -fno-rtti`; COM-on `-fno-exceptions -frtti`; production
  code stays RTTI-free). Leave dated historical analyses and module-local "no RTTI design"
  prose untouched. Verify `git grep` for obsolete global-only `-fno-rtti` claims in the active
  docs/config list is clean.

## 4. Verification, evidence, changelog and archive

- [x] 4.1 Run targeted verification: `python3 cmake/check_rtti_policy.py --root .`,
  `--self-test`, `python3 -m unittest tests/quality/rtti_gate_test.py`, CTest
  `nexigen_rtti_gate` in a COM-free and a COM configured tree, `nexigen_configure_equivalence`
  in both modes, canview/videoview/contracts/app compile-surface/negative/packaging smoke
  tests applicable in COM and COM-free, and the full static gate ladder
  `scripts/run-quality-gates.sh` plus `check_architecture_docs.py --root .`,
  `check_traceability.py --root .`, `check_vocabulary.py --root .`,
  `check_ratchet.py --root .`. Confirm the only explicit standalone `-frtti` left is the
  direct `nexigen_com_message_negative_compile` compiler invocation and explain it in
  evidence.
- [x] 4.2 Compile and pass 100% of unit/integration/CLI tests under Debug, Release
  (`-O3 -march=native -flto` with latency gates), TSan (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan
  (`-DNEXIGEN_ENABLE_ASAN=ON`) with `-j 64`, including COM and COM-free configurations, by
  running `scripts/run-test-matrix.sh -j 64` on the final change tree (all eight cells,
  sequential, no concurrent heavy builds/tests). Record in `design.md` "Recorded evidence" the
  tested revision (`git rev-parse HEAD` plus applied change working-tree state), date/host,
  exact command and whether `NEXIGEN_ICEORYX2_SOURCE_DIR` was set (plus path), per-cell
  configure/build/ctest wall times and passed/failed/skipped totals with named skips, all
  eight `PASS` and zero failures. If a cell is red, diagnose/fix root cause; never retry,
  filter, or lower thresholds/flags. Do not commit generated logs/summary.
- [x] 4.3 Update `CHANGELOG.md` with a new Unreleased entry summarizing ADR 0048, docs/config
  synchronization, CMake cleanup/removed anchor, RTTI policy gate/tests/CI wiring and the
  recorded eight-cell result. Inspect `git diff --name-status` for planned files only; run
  `openspec validate formalize-com-rtti --strict`, then run `graphify update .`, archive the
  change, and refresh facts with `python3 cmake/check_architecture_docs.py --root . --write`.
  Verify only expected facts cells change (`requirements 1501 -> 1502`, `scenarios 4277 ->
  4282`, `adrs 46 -> 47`, `archived_changes 314 -> 315`; headers/modules/edges/targets/
  source_cpp unchanged), run `--write` again (no changes), check mode, and
  `openspec validate --archived --strict` shows `formalize-com-rtti` valid (frozen older
  incomplete archives remain unchanged).

## Workflow follow-up

- Keep this change separate from metrics/telemetry compile-surface work; the only production
  files touched are RTTI-related CMake/tool anchor cleanup and test wiring. If localization of
  iceoryx2 behind a hidden boundary is ever desired, treat it as a new ADR/change with a
  concrete isolation design and benchmark/ABI proof rather than quietly reintroducing mixed
  RTTI flags.
- After archive, keep `docs/architecture.md`, `openspec/config.yaml`, ADR 0048 and
  `cmake/check_rtti_policy.py` synchronized; any future production RTTI use must go through a
  reviewed opt-out and architecture-rule update, not a hidden CMake flag.
