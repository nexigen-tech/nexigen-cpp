# ADR 0048 — Build-mode-wide RTTI policy for COM builds

- **Status:** Accepted
- **Date:** 2026-12-17
- **Scope:** `cmake/Optimizations.cmake`, `src/com/CMakeLists.txt`,
  `tools/nexigen-canview/CMakeLists.txt`, `tools/nexigen-videoview/CMakeLists.txt`,
  `tests/CMakeLists.txt`, `tests/contracts/payload_golden_test.cpp`,
  `benchmarks/recorder/CMakeLists.txt`,
  `tests/quality/fixtures/configure-baseline-com.tsv`,
  `cmake/check_rtti_policy.py`, `tests/quality/rtti_gate_test.py`,
  `scripts/run-quality-gates.sh`, `.github/workflows/ci.yml`,
  `quality/traceability.tsv`, `quality/build-budget.tsv`,
  `openspec/config.yaml`, `docs/architecture.md`,
  `docs/project-brief.md`, `docs/project-overview.md`,
  `docs/project-overview-rus.md`, `README.md`,
  `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`
- **Change:** `openspec/changes/formalize-com-rtti`
- **Specs:** `quality/definition-of-done`
- **Gates:** `cmake/check_rtti_policy.py` (production source scan and
  compile-command mode check), `tests/quality/rtti_gate_test.py`,
  `nexigen_rtti_gate`, `nexigen_rtti_gate_selftest`,
  `scripts/run-quality-gates.sh`, `nexigen_configure_equivalence`
- **Follows:** ADR 0015

## Context

iceoryx2 public C++ headers call `typeid` to derive service identity from
C++ type names, so a COM-enabled translation unit that includes them cannot be
compiled with `-fno-rtti`. The project historically compiled everything with
`-fno-exceptions -fno-rtti` and added local `-frtti` overrides on `com` and on
selected viewer/contract source files. That mixed `-fno-rtti` and `-frtti`
translation units linked into the same binaries and shared libstdc++ inline,
vtable and typeinfo symbols (`std::shared_ptr` control blocks,
`condition_variable_any`, `EdsDictionary`, polymorphic viewer types).

`close-full-test-matrix` (`dd6714b`) exposed the mixed-mode ABI problem in the
`asan-com` cell: 28 tests failed under UBSan before `cmake/Optimizations.cmake`
was changed to enable `-frtti` consistently for every project target when
`NEXIGEN_ENABLE_COM=ON`. COM-free builds remained `-fno-rtti`. The fix was
documented only in `docs/project-brief.md`; the architecture documents,
`openspec/config.yaml`, overview documents, `README.md` and
`docs/agents/architecture-rules.md` still described a global `-fno-rtti` or a
local `com` exception. Redundant per-target/per-source `-frtti` overrides and
an obsolete `tools/nexigen-canview/model/rtti_anchor.cpp` remained, and there
was no mechanical guard preventing production code from using RTTI constructs
now that COM builds compile them.

## Decision

RTTI mode is a **build-mode-wide** contract, not a per-target or per-source
knob:

- `-fno-exceptions` is always applied globally to every project target.
- `NEXIGEN_ENABLE_COM=OFF` builds use `-fno-rtti` for every project target
  through the shared `nexigen_options` target.
- `NEXIGEN_ENABLE_COM=ON` builds use `-frtti` for every project target through
  the same `nexigen_options` target. One RTTI/ABI mode per linked binary is
  the invariant; target- or source-level RTTI overrides are forbidden.
- `cmake/Optimizations.cmake` is the single source of truth:
  `-fno-exceptions` always, then one explicit branch selecting `-frtti` when
  COM is enabled and `-fno-rtti` otherwise.
- Production sources under `include/`, `src/`, `tools/`, `examples/` and
  `benchmarks/` never use `typeid`, `dynamic_cast`, `<typeinfo>`,
  `std::type_info`, `std::bad_cast` or `std::bad_typeid`. The ban is checked
  by `cmake/check_rtti_policy.py`, which strips comments and string/char/raw
  literals, scans tracked production C++ sources, names `path:line`, exits
  non-zero, and allows only an explicit per-line reviewed
  `// NX_ALLOW_RTTI <reason>` opt-out. Tests are excluded so explicit ABI
  pins and negative compile probes can use `typeid` under the build-mode flag.
- Every project compile command must carry the expected mode flag:
  `cmake/check_rtti_policy.py --compile-commands <path> --expect-rtti ON|OFF`
  requires `-frtti` with no `-fno-rtti` for COM builds and `-fno-rtti` with no
  `-frtti` for COM-free builds, naming the file and flags on mismatch. It runs
  in CTest (`nexigen_rtti_gate`) in every COM and COM-free build cell, and in
  CI; the source scan also runs in `scripts/run-quality-gates.sh` and the CI
  static checks.
- The standalone `nexigen_com_message_negative_compile` probe keeps its
  explicit `-frtti` argument because it is a direct compiler invocation used
  to exercise `com::concepts::Message` failure against iceoryx2 headers, not a
  CMake target and therefore outside `nexigen_options`.
- The policy is recorded in `docs/architecture.md`, `openspec/config.yaml`,
  `docs/project-brief.md`, `docs/project-overview*.md`, `README.md`,
  `docs/agents/architecture-rules.md` (rule 4.5) and
  `docs/agents/quality-gates.md`; the `quality/definition-of-done` spec states
  the mechanical contract.

## Rejected alternatives

- **Localize `-frtti` to `com` and a few boundary translation units.** Mixed
  RTTI/ODR across one binary is not ABI-safe while translation units share
  libstdc++ inline/vtable/typeinfo symbols; this is the exact failure observed
  in `close-full-test-matrix` (`asan-com`, 28 tests). A safe localization
  would require hiding every iceoryx2 include behind non-template compiled
  boundaries with hidden visibility, proving no RTTI-sensitive standard type
  crosses them, and still handling tools/tests that link `com`. That is a much
  larger isolation design, not a safe small change.
- **Patch or fork iceoryx2 to remove `typeid`.** Forks/pins add upstream
  maintenance and do not remove libstdc++ weak typeinfo/vtable sharing across
  project TUs; rejected in favor of one documented build-mode flag.
- **Keep per-target/per-source `-frtti` flags alongside a global mode.** Local
  overrides obscure the single decision, invite mixed-mode drift, and leave
  redundant workarounds such as `rtti_anchor.cpp`; `nexigen_options` must be
  the only RTTI-mode switch.

## Consequences

- COM-free builds remain strictly `-fno-exceptions -fno-rtti`; COM builds use
  `-fno-exceptions -frtti` for every project translation unit via shared
  options. `-fno-exceptions` never changes.
- Production code stays RTTI-construct-free in both modes; the compiler alone
  cannot reject constructs in COM builds, so `cmake/check_rtti_policy.py`
  enforces the prohibition and the compile-command check catches targets that
  bypass `nexigen_options`.
- No runtime behavior, hot-path latency, allocation, wire format or public API
  changes; COM builds already effectively used RTTI since `dd6714b`, and the
  cleanup preserves that effective setting with one explicit branch.
- The redundant `src/com` `INTERFACE -frtti`, canview/videoview local
  `-frtti` options and `model/rtti_anchor.cpp`, and the contracts test
  source-level `-frtti` are removed; the third-party iceoryx2 target is no
  longer mutated.
- Revisit if iceoryx2 drops `typeid` from its public headers, or if a concrete
  hidden-visibility isolation boundary with ABI and benchmark proof is
  designed as a new ADR/change.

### Verification references

- `python3 cmake/check_rtti_policy.py --root .`, `--self-test` and
  `python3 -m unittest tests/quality/rtti_gate_test.py`.
- CTest `nexigen_rtti_gate` / `nexigen_rtti_gate_selftest` in COM-free and COM
  trees, `nexigen_configure_equivalence` in both COM modes, and the eight-cell
  sequential matrix `scripts/run-test-matrix.sh -j 64` recorded in the change's
  `design.md` "Recorded evidence" and `CHANGELOG.md`.
- Static gates `scripts/run-quality-gates.sh`, `check_architecture_docs.py`,
  `check_traceability.py`, `check_vocabulary.py`, `check_ratchet.py`, and
  `openspec validate formalize-com-rtti --strict`.
