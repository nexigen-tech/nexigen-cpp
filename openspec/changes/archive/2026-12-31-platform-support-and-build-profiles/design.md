# Design

## Context

See `proposal.md` for motivation. The current tree already behaves as
Linux-only: core sources use Linux/POSIX APIs (`epoll`, `signalfd`, `inotify`,
`linux/capability.h`, `linux/watchdog.h`, `linux/ptp_clock.h`, `perf_event.h`,
`bpf.h`, procfs/cgroups, `pthread_setaffinity_np`, `CLOCK_MONOTONIC_RAW`), but
only selected optional tools guard `CMAKE_SYSTEM_NAME`. `CMakeLists.txt`
already requires CMake 3.28. Existing `packaging` and
`tools/nexigen-probe` specs already define COM-free package/tool behavior,
and `quality/definition-of-done` defines the COM-free/COM RTTI split; this
change supplies the missing platform/profile contract and mechanical
configuration check.

`openspec/config.yaml` currently says "cross-platform" and lists only seven
modules (`core`, `chrono`, `logging`, `metrics`, `tracing`, `diagnostics`,
`com`), while `cmake/layering.tsv` and `include/nexigen/` contain 18 modules.
Several existing quality tests assert mandatory marker strings in this file
(ADR 0122/480, ADR 0127/archive-fact-corrections, ADR 0136, ADR 0137/0138 and
related records), so synchronization must preserve those blocks.

No concurrent/atomic component, memory layout, `alignas(64)` placement,
per-thread shard sizing or `std::memory_order` choice changes in this design.

## Goals / Non-Goals

**Goals:**

- Make the Linux x86-64 Tier 1 / Linux ARM64 Tier 2 experimental platform
  contract explicit in ADR, a canonical reference page and `openspec/config.yaml`.
- Define the Base COM-free, Full COM+iceoryx2 and Seam stub build profiles with
  producer vs consumer requirements and their verification evidence.
- Fail closed with a clear diagnostic when configuring on a non-Linux host.
- Keep `openspec/config.yaml`'s module map mechanically synchronized with
  `cmake/layering.tsv` and reject outdated platform claims.
- Correct stale platform/profile statements in active documentation.

**Non-Goals:**

- No C++ production code, public header, API, wire/schema/config contract,
  runtime, ABI, hot-path, allocation or latency change.
- No new ARM64 CI/cross-compilation, no ARM64 latency/ABI guarantee, no
  Windows/macOS portability work.
- No change to packaging, COM backend, test matrix, coverage/traceability
  floors, or existing COM-free/COM/stub behavior; this change documents and
  guards them.
- No new standalone quality-gate script or registry.

## Decisions

### D1. Platform tiers and toolchain baseline

Document:

- **Tier 1:** Linux x86-64; CI baseline Ubuntu 24.04 runner / `gcc:15` container,
  production target Ubuntu 26.04 LTS. Toolchain: C++23, GCC 15.2+ and Clang 18+
  with C++23-capable libstdc++, CMake 3.28+, Ninja or Make, Python 3 for
  quality gates/observe asset embedding. x86-64 is the only architecture with
  CI, latency and package verification.
- **Tier 2 / experimental:** Linux ARM64; may compile using generic fallbacks
  (for example `Timestamp::now()` when x86 `__rdtsc` is unavailable and the
  aarch64 CRC32C path), but has no CI, latency, ABI, performance or packaging
  guarantee. The experimental status does not block code that happens to port.
- **Unsupported:** Windows, macOS, BSD and other POSIX systems.

Rust/cargo is required only to build the Full profile (producer requirement);
the installed COM package is self-contained and does not require Rust or an
iceoryx2 CMake package (ADR 0140). Clang/Rust CI versions remain documented as
the tested/ranged baseline; pinning exact toolchain versions is out of scope
and would be a separate dependency-hardening decision.

Alternatives rejected: continuing the "cross-platform" claim without
implementation; declaring ARM64 Tier 1 without an ARM64 CI/latency job;
declaring non-Linux experimental (contradicts the Linux/POSIX implementation).

### D2. Build profiles

- **Base / COM-free** (`NEXIGEN_ENABLE_COM=OFF`, default): supported base
  profile; no Rust/iceoryx2; `-fno-exceptions -fno-rtti`; base libraries and
  `nexigen-export` (when tools ON), opt-in `nexigen-probe`; COM-only modules,
  daemons, viewers, observe and bridge absent; installed package omits
  COM-facing headers and the eight `com_only` definitions-support headers and
  keeps the four `both` rows. Verified by the four COM-free matrix cells,
  `coverage` tier and COM-free packaging smoke. This formalizes existing
  `packaging`/`nexigen-probe` requirements.
- **Full / COM + iceoryx2** (`NEXIGEN_ENABLE_COM=ON`,
  `NEXIGEN_COM_BACKEND=iceoryx2` default): producer needs Rust/cargo and the
  pinned iceoryx2 fetch; `-fno-exceptions -frtti`; all 18 modules and enabled
  COM tools/viewers; installed package bundles private archives and licenses
  without `find_dependency(iceoryx2-cxx)`. Verified by the four COM matrix
  cells, `coverage-com` and COM packaging smoke; ns-class latency gates only on
  dedicated hardware.
- **Seam / stub** (`NEXIGEN_ENABLE_COM=ON`, `NEXIGEN_COM_BACKEND=stub`):
  non-production, test-only, no Rust/iceoryx2, fail-closed in-process seam;
  packaging contract/stub smoke only; explicitly absent from production matrix
  cells and release artifacts.
- Orthogonal feature options (`NEXIGEN_BUILD_TOOLS`, `NEXIGEN_BUILD_PROBE`,
  `NEXIGEN_BUILD_OBSERVE`, `NEXIGEN_BUILD_BRIDGE`, viewers/GUI, MCAP,
  sanitizers/coverage, `NEXIGEN_NATIVE_ARCH`, `NEXIGEN_STRICT_LATENCY_TESTS`)
  are not platform profiles. Runtime prerequisites (cgroup v2, vcan,
  `/dev/watchdog`, `/dev/shm`, capabilities, OpenGL/X11, OpenSSL, privileged
  probe) are listed separately from build support.

Alternatives rejected: creating a new profile for every optional tool; removing
the COM-free profile (would contradict packaging/probe specs and require a
larger product decision); treating stub as a supported release variant.

### D3. Early fail-closed Linux guard in CMake

Add an `if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")` check immediately after
`project(...)` in root `CMakeLists.txt` with a `FATAL_ERROR` naming Linux-only
support and the Tier 1 Linux x86-64 / Tier 2 Linux ARM64 experimental split.
The check must run after `project()` because `CMAKE_SYSTEM_NAME` is established
during project initialization, and before module subdirectories. Supported
Linux configurations keep the same parse/options as before.

Alternatives rejected: relying on compiler/linker failures on non-Linux (poor
diagnostic and partial configure); omitting the guard because ARM64 Tier 2
still needs Linux (`CMAKE_SYSTEM_NAME` remains `Linux` for ARM64, so the guard
does not block Tier 2).

### D4. Synchronize `openspec/config.yaml`

Replace the `cross-platform` wording, update `Target Environment` to the Tier
1/toolchain/profile contract (including producer-vs-consumer Rust note), and
replace the seven-line namespace map with all 18 modules from
`cmake/layering.tsv`:

`app`, `canopen`, `chrono`, `com`, `contracts`, `core`, `diagnostics`, `exec`,
`hw`, `logging`, `metrics`, `phm`, `recorder`, `runtime`, `sm`, `synchro`,
`tracing`, `wire`.

Keep the mapping format `nexigen::<module> -> include/nexigen/<module>/, ...`
and preserve existing marker paragraphs required by quality tests (ADRs 0122,
0127, 0136, 0137, 0138, 0140, archive-fact corrections, public-surface ceiling
480, etc.). Add a short link/statement for `docs/platform-support.md` and the
platform/profile contract without adding an inventory that can go stale.

### D5. Mechanical check in `cmake/check_architecture_docs.py`

Extend the existing compiler-free architecture-docs gate rather than adding a
new script or registry:

- Parse the `openspec/config.yaml` namespace-map lines (simple line/regex
  parser, no PyYAML) into `module -> path`.
- Compare the module set exactly with `parse_table(openspec/config.yaml)`-
  independent `cmake/layering.tsv` modules: missing, extra, duplicate or
  malformed entries fail with file/line/module diagnostic.
- Require each map path to contain/start with `include/nexigen/<module>/`.
- Reject `cross-platform` (case-insensitive) in the project/platform context
  of `openspec/config.yaml`.
- Run the check as part of the normal architecture-docs validation, so it is
  covered by `scripts/run-quality-gates.sh`, CI, pre-commit and CTest.
- Update the gate's `--self-test` and `tests/quality/architecture_docs_gate_test.py`
  fixtures to include a valid and invalid `openspec/config.yaml`; update the
  gate description in `docs/agents/quality-gates.md`.

Alternatives rejected: a standalone `check_platform_support.py` (duplicates
gate runner wiring); a test-only check outside pre-commit/CI; parsing YAML with
PyYAML (project's compiler-free gates avoid that dependency).

### D6. Capability, tests and documentation

Add new capability `quality/platform-support` (standard, fully bound) with a
small test suite `tests/quality/platform_support_test.py` (<=500 lines,
registered in both Python CTest branches with quality label, timeout 120 and
skip-77) plus self-test/fixture coverage in
`tests/quality/architecture_docs_gate_test.py`. Scenarios bind:
Tier 1/Tier 2 documentation consistency; fail-closed non-Linux guard; Linux
x86-64 configure availability; Base/Full/Stub profile guarantees; config map
equality; missing/extra/duplicate/malformed config failures; cross-platform
rejection; existing config markers preserved; active docs truthfulness.

Add `docs/platform-support.md` as the canonical reference, ADR `0141` (next
ADR number) and index row; link from README, architecture, project-overview
pages, `AGENTS.md`, `openspec/config.yaml`, and add to `mkdocs.yml` navigation.
Correct stale active prose: `docs/project-brief.md` claims about
x86-64/ARM64, COM-free `chronod`, and fixed CTest counts; `docs/project-overview.md`
stale 142 CTest count; update `CHANGELOG.md`, `docs/agents/quality-gates.md`,
and generated facts/ADR-index/traceability/risk rows through the normal
closeout gates.

## Risks / Trade-offs

- [Existing quality tests assert specific strings in `openspec/config.yaml`] →
  Preserve all mandated marker paragraphs while replacing only the
  platform/module-map text; run the full quality-gate suite.
- [Synthetic architecture-docs fixtures lack `openspec/config.yaml`] → Add a
  minimal valid config fixture to affected fixture helpers and add explicit
  missing/malformed/duplicate/cross-platform negative fixtures; keep the check
  fail-closed on the real tree.
- [Non-Linux CMake guard cannot be exercised on a Linux CI host directly] →
  Verify the guard text/placement with the platform-support test and an
  isolated CMake/message fixture if practical; Linux configure tests ensure no
  regression for supported profiles.
- [Tier 2 ARM64 wording could be read as a guarantee] → State explicitly no
  CI/latency/ABI/package guarantees and list x86-specific fast paths/fallbacks;
  do not add ARM64 to the Tier 1 table.
- [Profile documentation can drift from packaging behavior] → Tie profile
  statements to existing `packaging`/`nexigen-probe` specs and run their
  packaging contract/smoke tests; keep the new text concise and linked.
- [Adding capability/test/facts churn] → Keep the new test small, follow the
  existing capability/test registration pattern, and update risk/traceability/
  quality summary through standard gates.
- [No runtime or latency benefit from this change] → Explicitly record zero
  hot-path/allocation/layout impact; do not touch production C++.

## Migration Plan

1. Add ADR/`docs/platform-support.md` and synchronize active docs/config with
   the Tier 1/Tier 2 and profile contract.
2. Add CMake Linux guard and config-map mechanical check with fixtures/tests.
3. Add `quality/platform-support` capability/test and bind scenario annotations;
   update traceability/risk/quality summary and facts/ledger closeout.
4. Run static gates, OpenSpec strict validations, platform/architecture tests,
   packaging contract/smoke in COM-free/COM/stub, and the required
   Debug/Release/TSan/ASan checks.
5. Rollback: revert docs/config/CMake guard/check and remove the new capability
   test/records; runtime/package behavior is otherwise unaffected.

## Open Questions

None.
