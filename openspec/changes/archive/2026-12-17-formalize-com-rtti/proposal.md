# Proposal

## Why

`close-full-test-matrix` (commit `dd6714b`) fixed the `asan-com` mixed-RTTI ABI failures by
adding a build-wide `-frtti` for COM-enabled builds in `cmake/Optimizations.cmake` after the
global `-fno-rtti`. That made every COM-build TU use one RTTI mode because iceoryx2 public
headers call `typeid` and mixing `-fno-rtti`/`-frtti` produced conflicting weak
typeinfo/vtables in libstdc++ types (`std::shared_ptr` control blocks,
`condition_variable_any`, `EdsDictionary`; 28 tests failed under UBSan before the fix). The
change was documented only in `docs/project-brief.md`; the rest of the repository still
describes the old policy and has no mechanical guard:

- `docs/architecture.md` still says global `-fno-exceptions -fno-rtti` (principles and §7) and
  "ради cold-path ... `com` локально включает RTTI" (§4.2), which is no longer true: in a COM
  build RTTI is enabled for every project TU.
- `openspec/config.yaml` mandate 2 still declares a global `-fno-rtti` enforced in CMake;
  `docs/project-overview.md`, `docs/project-overview-rus.md` and build notes in `README.md`
  state `-fno-rtti` without the COM-mode exception.
- There is no ADR/decision record for the COM-wide RTTI mode, no rule in
  `docs/agents/architecture-rules.md`, and no gate preventing production code from using
  `typeid`, `dynamic_cast`, `<typeinfo>`, `std::type_info`, `std::bad_cast` or
  `std::bad_typeid` now that the compiler no longer rejects those constructs in COM builds.
- Legacy per-target and per-source `-frtti` overrides remain in `src/com/CMakeLists.txt`
  (mutating `iceoryx2-cxx::static-lib-cxx`), `tools/nexigen-canview/CMakeLists.txt` (plus the
  now-redundant `tools/nexigen-canview/model/rtti_anchor.cpp`), `tools/nexigen-videoview/CMakeLists.txt`
  and `tests/CMakeLists.txt` (`payload_golden_test.cpp`). They are redundant under the global
  COM flag and obscure the single build-mode decision.
- The configure baseline deliberately ignores `nexigen_options` compile options, so it does
  not verify the RTTI mode; a configured tree could drift without any test noticing.

**Decision:** formalize the COM-wide RTTI mode rather than localize it. Localizing `-frtti` to
`com` and a few boundary TUs is not ABI-safe while all TUs link into the same binaries and
share libstdc++ inline/vtable/typeinfo symbols; it would require hiding every iceoryx2 include
behind non-template compiled boundaries with hidden visibility and guaranteeing no
RTTI-sensitive standard type crosses them, which is a much larger change and still leaves
tools/tests linking `com` mixed. The formalized policy is: `-fno-exceptions` always; COM-free
builds use `-fno-rtti`; COM-enabled builds use `-frtti` for every project TU through the
shared options target; production code remains RTTI-construct-free and is enforced by a new
mechanical gate.

## What Changes

- **Add ADR 0048 and synchronize the documented policy.** Record the decision, the iceoryx2
  `typeid` requirement, the mixed-RTTI/ODR/ABI failure evidence, rejected localization
  alternatives and consequences in `docs/adr/0048-com-rtti-mode.md`. Update
  `docs/architecture.md` (principles, `com` module note, §7 contracts), `openspec/config.yaml`
  mandate 2, `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md`, `README.md`, and `docs/agents/architecture-rules.md` (new
  rule 4.5 `[now]` plus refinement log) so every active description says COM-free
  `-fno-exceptions -fno-rtti`, COM-on `-fno-exceptions -frtti` build-wide, why the exception
  exists, and that production code never uses RTTI constructs. Dated historical analyses and
  module-local prose that means "no RTTI usage in this module" stay unchanged.
- **Make `cmake/Optimizations.cmake` the single source of truth.** Always apply
  `-fno-exceptions`; apply `-frtti` when `NEXIGEN_ENABLE_COM` is ON and `-fno-rtti` when it is
  OFF in one explicit branch (removing the current `-fno-rtti` followed by `-frtti` override),
  with comments citing ADR 0048. Remove the redundant per-target/per-source overrides:
  `src/com/CMakeLists.txt` `target_compile_options(static-lib-cxx INTERFACE -frtti)`,
  `tools/nexigen-canview/CMakeLists.txt` model/source `-frtti` and the obsolete
  `model/rtti_anchor.cpp` (delete file and remove from `NEXIGEN_CANVIEW_MODEL_SOURCES`),
  `tools/nexigen-videoview/CMakeLists.txt` model/source `-frtti`, and the source-level
  `-frtti` on `tests/contracts/payload_golden_test.cpp` (update its comment). Keep the
  explicit `-frtti` in the standalone `nexigen_com_message_negative_compile` compiler
  command because that probe invokes the compiler directly without CMake target options. Attach
  `nexigen_options` to any standalone test target that currently bypasses it
  (`nexigen_core_mandate_standalone_tests`, and
  `nexigen_app_policy_hooks_without_support_negative` if present in the configured mode) so
  the mode gate covers every project TU. Update the COM configure-baseline fixture for the
  removed viewer override and verify both configure baselines.
- **Add a mechanical RTTI policy gate and tests.** New `cmake/check_rtti_policy.py`:
  - default source scan over tracked production sources in `include/`, `src/`, `tools/`,
    `examples/` and `benchmarks/` (comments and string/char literals stripped) rejects
    `typeid`, `dynamic_cast`, `<typeinfo>`, `std::type_info`, `std::bad_cast` and
    `std::bad_typeid`, prints `path:line: ...` and exits non-zero; a per-line
    `// NX_ALLOW_RTTI` opt-out with a reason is allowed for future reviewed exceptions; tests
    are excluded so ABI-pin/negative tests can use `typeid` under their build mode;
  - `--compile-commands PATH --expect-rtti ON|OFF` reads `compile_commands.json`, filters
    project sources under `include/`, `src/`, `tests/`, `tools/`, `examples/` and `benchmarks/`
    (excluding build/`_deps` paths), and requires every project compile command to carry
    `-frtti` for COM ON or `-fno-rtti` for COM OFF, with the opposite flag absent and at least
    one project TU checked; it fails naming the file and flags on mismatch;
  - `--self-test` covers source-scan and compile-command fixtures.
  Add `tests/quality/rtti_gate_test.py` scenario tests for both parts (each forbidden token,
  include form, comment/literal ignore, allow marker, tests exclusion, ON/OFF success, wrong
  flag/opposite flag/both flags/missing file/empty project set failure, project-path
  filtering). Register `nexigen_rtti_gate` (runs sources + `--compile-commands
  ${CMAKE_BINARY_DIR}/compile_commands.json --expect-rtti ${NEXIGEN_ENABLE_COM}`) and
  `nexigen_rtti_gate_selftest` in `tests/CMakeLists.txt` with the Python-absent
  `SKIP_RETURN_CODE 77` fallback, add the gate to `scripts/run-quality-gates.sh` and the CI
  static-gate steps in `.github/workflows/ci.yml` (source scan only before configure), add the
  test names to the `quality/definition-of-done` row/note in `quality/traceability.tsv`, and
  update `docs/agents/quality-gates.md` with the gate table row, mode-behavior paragraph and
  configure-equivalence note.
- **Verify, record evidence and refresh facts.** Run targeted builds and tests for the touched
  CMake targets (canview/videoview/contracts/app compile-surface/negative probes/packaging
  smoke in COM and COM-free as applicable) and the full sequential eight-cell matrix
  `scripts/run-test-matrix.sh -j 64` on the final change tree; record commit/revision, host,
  commands, per-cell test totals/skips/wall time, all eight `PASS` and zero failures in
  `design.md` "Recorded evidence" and `CHANGELOG.md`. Add the `quality/definition-of-done` delta
  spec; after archive refresh facts: `requirements 1501 -> 1502`, `scenarios 4277 -> 4282`,
  `adrs 46 -> 47`, `archived_changes 314 -> 315`; headers/modules/edges/targets/source_cpp
  stay unchanged. No `include/` headers change, so no Doxygen updates or Mermaid path/edge
  changes are required; `docs/architecture.md` gets the synchronized policy text and refreshed
  facts region via `--write`.

## Capabilities

### Modified Capabilities

- `quality/definition-of-done`: RTTI mode follows the build mode uniformly (COM-free
  `-fno-rtti`, COM-enabled `-frtti` through shared options, no local overrides), production
  code in the maintained source directories is mechanically checked free of RTTI constructs,
  and ADR/architecture/config/quality documentation state the same exception.

## Impact

- **Files:** new `docs/adr/0048-com-rtti-mode.md`, `cmake/check_rtti_policy.py`,
  `tests/quality/rtti_gate_test.py`; modified `cmake/Optimizations.cmake`,
  `src/com/CMakeLists.txt`, `tools/nexigen-canview/CMakeLists.txt`,
  `tools/nexigen-videoview/CMakeLists.txt`, `benchmarks/recorder/CMakeLists.txt`,
  `tests/CMakeLists.txt`,
  `tests/quality/fixtures/configure-baseline-com.tsv` (if the removed viewer option changes the
  dump), `scripts/run-quality-gates.sh`, `.github/workflows/ci.yml`,
  `quality/traceability.tsv`, `quality/build-budget.tsv`, `docs/architecture.md`,
  `openspec/config.yaml`,
  `docs/project-brief.md`, `docs/project-overview.md`, `docs/project-overview-rus.md`,
  `README.md`, `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`,
  `CHANGELOG.md`, the `quality/definition-of-done` spec delta/main spec (via archive) and
  generated facts regions; delete `tools/nexigen-canview/model/rtti_anchor.cpp`. No
  `include/`/library-source behavior or public API changes.
- **Gates:** `python3 cmake/check_rtti_policy.py --root .`, its `--self-test` and
  `tests/quality/rtti_gate_test.py`, CTest `nexigen_rtti_gate` in COM-free and COM trees,
  `nexigen_configure_equivalence`, `scripts/run-quality-gates.sh`,
  `check_architecture_docs.py --root .`, `check_traceability.py`,
  `openspec validate formalize-com-rtti --strict`, targeted canview/videoview/contracts/
  packaging tests, and the full eight-cell matrix.
- **Performance / latency / memory:** no runtime behavior, hot-path, allocation, latency or
  wire-format change. COM-enabled builds already use RTTI enabled since `dd6714b`; switching
  from `-fno-rtti -frtti` to a single `-frtti` preserves the effective setting while making it
  explicit. COM-free builds keep `-fno-exceptions -fno-rtti`. No concurrent/atomic components
  are touched.
- **Risk:** deleting the redundant `rtti_anchor.cpp` and local viewer/contract source options
  must be proven by COM canview/videoview/contracts tests and the full matrix; the source gate
  must strip comments/literals and exclude tests to avoid false positives; updating the COM
  configure fixture must match the regenerated dump exactly. The full matrix takes ~39 minutes
  sequentially and must run alone (AGENTS.md).
