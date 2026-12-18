# Proposal

## Why

The nine definitions-support headers introduced across ADR 0022/0046/0047/0050 are currently
maintained as duplicated hardcoded lists:

- `cmake/check_layering.py` imports a hardcoded `DEFINITIONS_SUPPORT` frozenset (nine entries,
  lines 99–108) to decide which cross-module `detail/` includes are allowed.
- `tests/quality/install_surface_test.py` hardcodes the same nine paths in
  `DEFINITIONS_SUPPORT` (lines 33–43).
- `tests/packaging/smoke_test.sh` repeats them in a `find ! -path ...` chain and in separate
  `both` / `com_only` shell loops (lines 103–132); its comments still mention two COM-free
  headers from an earlier wave.
- Root `CMakeLists.txt` hardcodes the install rules for the same headers (lines 340–348), and
  has grown to **399 lines** against the `check_build_budget.py` ceiling of **400** — leaving
  no headroom for the next support header or install line.
- `docs/agents/architecture-rules.md` rule 3.6/7.2, `docs/agents/quality-gates.md` and the
  `packaging` spec repeat the nine-header list in prose; `cmake/check_detail_privacy.py` and
  `tests/packaging/public_headers/CMakeLists.txt` still describe stale "two"/"eight" app
  detail counts in doc comments.

The last compile-surface changes (`metrics-meter-compile-surface`, ADR 0050) had to edit all
of these copies; adding the next support header or changing a COM mode will repeat that error
prone edit. Root CMake's one-line margin also means the next architectural change can fail the
root-file budget simply by adding an install line.

## What Changes

- **Add a single registry `cmake/definitions-support.tsv`.** Strict five-column TSV:
  `# header\tcom_mode\towner\tadr\treason` with **nine rows** currently:
  - six `com_only`: `nexigen/app/detail/application_impl.hpp`,
    `application_impl_definitions.hpp`, `application_impl_state.hpp`,
    `application_instruments_definitions.hpp`, `application_supervision.hpp`,
    `iceoryx2_policy_impl.hpp`;
  - three `both`: `nexigen/app/detail/telemetry_core_impl.hpp`,
    `nexigen/app/detail/policies_impl.hpp`, `nexigen/metrics/detail/meter_impl.hpp`.
  Add `cmake/check_definitions_support.py` (shared parser + `--root` gate + `--self-test`) and
  `cmake/DefinitionsSupport.cmake` (configure-time loader + `nexigen_install_definitions_support()`
  install helper). Validation rejects missing/malformed header, wrong field count, duplicate
  header, unknown `com_mode`, header not under `include/nexigen/.../detail/`, missing header
  file, owner mismatch (path module ≠ owner), missing reason and missing/invalid ADR token.
- **Use the registry everywhere.** `cmake/check_layering.py` loads the allowed set from
  `cmake/definitions-support.tsv` instead of its hardcoded frozenset (missing/invalid manifest
  fails the gate); `tests/quality/install_surface_test.py` derives the expected installed set
  from the same manifest via the shared module; `tests/packaging/smoke_test.sh` parses the TSV
  in Bash and checks exactly the rows allowed for `COM_BUILD` (three `both` in COM-free, all
  nine in COM) with no hardcoded support paths; `tests/packaging/public_headers/CMakeLists.txt`
  and `cmake/check_detail_privacy.py` doc comments point to the registry; packaging smoke
  remains Python-free (pure awk/Bash parsing).
- **Shrink root `CMakeLists.txt` install logic.** Include `DefinitionsSupport.cmake` near the
  top module includes, replace the nine hardcoded install lines/comments (lines 340–348) with
  `nexigen_install_definitions_support()` that installs exactly the manifest rows selected by
  `NEXIGEN_ENABLE_COM` under `${CMAKE_INSTALL_INCLUDEDIR}/<header directory>`. Root
  `CMakeLists.txt` drops from 399 to ≤ 395 lines (check_build_budget ceiling 400 stays
  unchanged; target leaves at least 5 lines headroom), without changing target properties,
  source lists or configure baseline dumps.
- **Add tests and wire the gate.** `tests/quality/definitions_support_test.py` exercises valid
  manifest loading, `both`/`com_only` selection, duplicate/malformed/unknown-mode/missing-file/
  wrong-owner/bad-ADR/missing-reason rejection, and consistency of the committed manifest with
  actual `include/` files and `docs/adr/` references. Register CTest
  `nexigen_definitions_support_gate` (root manifest validation) and
  `nexigen_definitions_support_gate_selftest` (scenario test) in `tests/CMakeLists.txt` with
  the Python-absent `SKIP_RETURN_CODE 77` fallback; add `check_definitions_support` to
  `scripts/run-quality-gates.sh` and the CI static-gate steps in `.github/workflows/ci.yml`
  (no CI parallelism changes); update `tests/quality/layering_gate_test.py` fixtures to create
  the manifest and cover manifest-driven allow/deny cases; add test identifiers/notes to
  `quality/traceability.tsv`.
- **Document the decision and sync specs.** Write ADR 0051
  (`docs/adr/0051-definitions-support-registry.md`), update
  `docs/agents/architecture-rules.md` rules 3.6/7.2 and refinement log,
  `docs/agents/quality-gates.md` detail-privacy/packaging/gate-table notes,
  `docs/architecture.md`/`docs/project-brief.md` where the support set is described (point to
  the registry), `openspec/specs/packaging/spec.md` via a delta making the registry the
  authority for installed detail exceptions, add a `quality/definition-of-done` requirement
  with three scenarios for the single registry/fail-fast/COM-mode semantics, and update
  `CHANGELOG.md`. Refresh generated facts after archive (`requirements 1504 -> 1505`,
  `scenarios 4289 -> 4292`, `adrs 49 -> 50`, `archived_changes 317 -> 318`; headers/modules/
  edges/targets/source_cpp unchanged at 617/567/50, 19, 68, 32, 247).

No runtime, compiled-library, public-header or install-surface path changes: the same nine
headers remain installed in the same destinations/modes, and only how the list is declared,
validated and consumed changes.

## Capabilities

### Modified Capabilities

- `packaging`: the installed `detail/` exceptions are exactly the rows of
  `cmake/definitions-support.tsv` allowed for the build's COM mode (`both` in both modes,
  `com_only` only with COM), with no other detail or source file installed under include.
- `quality/definition-of-done`: the definitions-support registry is the single declaration of
  installed detail exceptions and allowed cross-module detail includes; CMake install,
  layering gate, install-surface test and packaging smoke consume it; invalid/missing rows
  fail fast and installed detail files equal the allowed rows for the COM mode.

## Impact

- **Files:** new `cmake/definitions-support.tsv`, `cmake/check_definitions_support.py`,
  `cmake/DefinitionsSupport.cmake`, `tests/quality/definitions_support_test.py`,
  `docs/adr/0051-definitions-support-registry.md`; modified root `CMakeLists.txt`,
  `cmake/check_layering.py`, `tests/quality/layering_gate_test.py`,
  `tests/quality/install_surface_test.py`, `tests/packaging/smoke_test.sh`,
  `tests/packaging/public_headers/CMakeLists.txt`, `cmake/check_detail_privacy.py` (docstring),
  `tests/CMakeLists.txt`, `scripts/run-quality-gates.sh`, `.github/workflows/ci.yml`,
  `quality/traceability.tsv`, `docs/agents/{architecture-rules.md,quality-gates.md}`,
  `docs/architecture.md`, `docs/project-brief.md`, `openspec/specs/{packaging,
  quality/definition-of-done}/spec.md` (via archive), `CHANGELOG.md`, generated facts
  regions. No `include/` or `src/` C++ files change.
- **Gates:** `check_definitions_support.py --root .`/`--self-test`,
  `nexigen_definitions_support_gate`/`_selftest`, `check_layering.py` + layering gate tests,
  `install_surface_test.py`, `tests/packaging/smoke_test.sh` COM/COM-free,
  `nexigen_configure_equivalence`, `check_build_budget.py` (root CMake lines ≤ 400),
  `scripts/run-quality-gates.sh`, architecture-docs/traceability/vocabulary/ratchet,
  `openspec validate definitions-support-registry --strict`.
- **Performance / latency / memory / APIs:** none. No compiled code, runtime behavior, public
  header, installed path, target property, allocation or hot-path changes; only build-tooling,
  CMake install helper, tests, docs/specs/metadata change. Root `CMakeLists.txt` shrinks by
  ≥ 4 lines and remains under the existing 400-line ceiling without changing the budget.
- **Risk:** moving the allowlist out of `check_layering.py` could silently disable the implicit
  definitions-support exception if the manifest is missing/malformed; the parser must fail
  closed (missing/invalid manifest = layering gate failure, not empty allowlist). Layering tests
  and packaging smoke must keep their existing cases passing while using the shared registry;
  shell parsing of TSV must handle comments/tabs without requiring Python, and the nine
  installed paths/modes must remain byte-for-byte identical after switching CMake install to the
  helper. Update compile/configure fixtures only if a target property unexpectedly changes
  (install rules are not in `ConfigureBaseline`; both fixtures should remain unchanged).
