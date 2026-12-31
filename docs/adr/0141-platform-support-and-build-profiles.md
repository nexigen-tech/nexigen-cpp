# ADR 0141: Platform support tiers and build profiles

- **Status:** Accepted
- **Date:** 2026-12-31
- **Deciders:** nexigen-cpp maintainers
- **Change:** `platform-support-and-build-profiles`
- **Related:** ADR 0015, ADR 0048, ADR 0136, ADR 0140

## Context

The implementation and packaging are Linux-only: core sources use Linux/POSIX
interfaces (`epoll`, `signalfd`, `inotify`, `linux/capability.h`,
`linux/watchdog.h`, `linux/ptp_clock.h`, `perf_event.h`, `bpf.h`, procfs and
cgroup v2, `pthread_setaffinity_np`, `CLOCK_MONOTONIC_RAW`), and only selected
optional tools carried `CMAKE_SYSTEM_NAME` guards. Active configuration and
documentation still generalized beyond Linux, listed an incomplete seven-module
namespace map, and left the supported toolchain baseline and the Base/Full/Stub
build-profile guarantees implicit. A non-Linux configure therefore failed during
compilation instead of immediately naming the supported platform contract.

## Decision

### D1 — Platform support tiers and toolchain baseline

- **Tier 1: Linux x86-64.** The only supported, verified platform. CI baseline
  is the Ubuntu 24.04 runner and `gcc:15` container; the production target is
  Ubuntu 26.04 LTS. Toolchain baseline: C++23 without compiler extensions,
  GCC 15.2+ and Clang 18+ with a C++23-capable libstdc++, CMake 3.28+, Ninja
  or Make, and Python 3 for quality gates and `nexigen-observe` asset
  embedding. Only Linux x86-64 carries CI, latency, ABI and package
  verification.
- **Tier 2 / experimental: Linux ARM64.** May compile through existing generic
  fallbacks (for example `Timestamp::now()` when x86 `__rdtsc` is unavailable
  and the aarch64 CRC32C path), but has **no CI, latency, ABI, performance or
  package guarantee**. Experimental status does not block code that happens to
  port. `CMAKE_SYSTEM_NAME` remains `Linux` on ARM64.
- **Unsupported: non-Linux platforms.** Windows, macOS, BSD and other POSIX
  systems are unsupported. Configuring them fails closed before module setup.

### D2 — Build profiles

- **Base / COM-free** (`NEXIGEN_ENABLE_COM=OFF`, default): supported base
  profile. No Rust/iceoryx2; `-fno-exceptions -fno-rtti`; base libraries plus
  `nexigen-export` when tools are enabled and opt-in `nexigen-probe`.
  COM-only modules, infrastructure daemons (`nexigen-exec`, `nexigen-recd`,
  `nexigen-chronod`, `nexigen-sm`, `nexigen-phmd`), viewers, observe and
  bridge are absent. The installed package omits COM-facing headers and the
  eight `com_only` definitions-support headers while keeping the four `both`
  rows. Verified by the four COM-free matrix cells, the `coverage` tier and
  COM-free packaging smoke.
- **Full / COM + iceoryx2** (`NEXIGEN_ENABLE_COM=ON`,
  `NEXIGEN_COM_BACKEND=iceoryx2` default): all 18 modules and enabled COM
  tools/viewers; `-fno-exceptions -frtti` build-mode-wide (ADR 0048). The
  **producer** needs Rust/cargo and the pinned iceoryx2 fetch. The installed
  **consumer** package is self-contained: it bundles the private archives and
  licenses, defines `nexigen::_com_backend_iceoryx2`, and never calls
  `find_dependency(iceoryx2-cxx)` or requires Rust/iceoryx2 (ADR 0140).
  Verified by the four COM matrix cells, the `coverage-com` tier and COM
  packaging smoke; ns-class latency gates are meaningful only on dedicated
  hardware.
- **Seam / stub** (`NEXIGEN_ENABLE_COM=ON`, `NEXIGEN_COM_BACKEND=stub`):
  non-production, test-only, fail-closed in-process seam. No Rust/iceoryx2
  and no iceoryx2 artifacts; packaging contract/stub smoke only. Explicitly
  absent from production matrix cells and release artifacts, and never a
  release profile.

Optional feature options (`NEXIGEN_BUILD_TOOLS`, `NEXIGEN_BUILD_PROBE`,
`NEXIGEN_BUILD_OBSERVE`, `NEXIGEN_BUILD_BRIDGE`, viewer/GUI options, MCAP,
sanitizers/coverage, `NEXIGEN_NATIVE_ARCH`, `NEXIGEN_STRICT_LATENCY_TESTS`)
are orthogonal to platform profiles. Runtime prerequisites (cgroup v2, vcan,
`/dev/watchdog`, `/dev/shm`, capabilities, OpenGL/X11, OpenSSL, privileged
probe) are documented separately from build support.

### D3 — Early fail-closed Linux guard

Root `CMakeLists.txt` checks `CMAKE_SYSTEM_NAME` immediately after
`project(...)` and raises `FATAL_ERROR` on non-Linux hosts, naming Linux-only
support and the Tier 1 Linux x86-64 / Tier 2 Linux ARM64 experimental split.
The guard runs before options, dependencies and module subdirectories; supported
Linux configurations keep their existing parse and options.

### D4 — Synchronized module map and mechanical check

`openspec/config.yaml` carries the Tier 1/Tier 2 and profile context plus the
exact 18-module map from `cmake/layering.tsv`
(`app`, `canopen`, `chrono`, `com`, `contracts`, `core`, `diagnostics`, `exec`,
`hw`, `logging`, `metrics`, `phm`, `recorder`, `runtime`, `sm`, `synchro`,
`tracing`, `wire`), each rooted at `include/nexigen/<module>/`, while
preserving all existing ADR and registry markers. The compiler-free
`check_platform_config` validation in `cmake/check_architecture_docs.py`
parses the map without PyYAML, requires exact module-set equality with
`cmake/layering.tsv`, validates each include path, and rejects missing, extra,
duplicate or malformed rows and any forbidden generalization token. The normal
architecture-docs gate invokes it.

### D5 — Canonical documentation, capability and verification

`docs/platform-support.md` is the canonical reference (tiers, toolchain,
profiles, producer-vs-consumer distinction, orthogonal options and runtime
prerequisites), linked from `README.md`, `docs/architecture.md`,
`docs/project-overview.md`, `docs/project-overview-rus.md`,
`docs/project-brief.md`, `AGENTS.md`, `openspec/config.yaml` and `mkdocs.yml`.
The new capability `quality/platform-support` binds every scenario in
`tests/quality/platform_support_test.py`, with negative config fixtures in
`cmake/check_architecture_docs.py --self-test` and
`tests/quality/architecture_docs_gate_test.py`. Active prose removes stale
ARM64 Tier 1 claims, the COM-free `nexigen-chronod` claim and fixed
hand-written CTest counts.

## Rejected alternatives

- **Keep the old platform generalization claim** without implementation —
  rejected: contradicts Linux/POSIX-only sources and packaging.
- **Declare Linux ARM64 Tier 1** without an ARM64 CI, latency, ABI or package
  job — rejected: no verified evidence.
- **Declare non-Linux platforms experimental** — rejected: contradicts the
  Linux/POSIX implementation and would hide late compilation failures.
- **Rely on compiler/linker failures on non-Linux** — rejected: poor
  diagnostic and partial configure work before failure.
- **Remove the COM-free profile** — rejected: contradicts existing packaging
  and probe contracts and is a larger product decision.
- **Treat stub as a supported release variant** — rejected: the stub seam is
  non-production and test-only.
- **Create a new profile per optional tool or add PyYAML/standalone config
  gate** — rejected: options are orthogonal and the existing compiler-free
  architecture-docs gate is the single owner.

## Risks and migration

- Existing quality tests assert exact marker strings in `openspec/config.yaml`;
  synchronization preserves every mandated marker paragraph and runs the full
  quality-gate suite.
- Synthetic architecture-docs fixtures lacked `openspec/config.yaml`; they now
  write a minimal valid map, and explicit missing/extra/duplicate/malformed and
  forbidden-token fixtures fail closed.
- Non-Linux configure cannot be exercised natively on Linux CI; the test
  exercises the guard block behavior with a synthetic non-Linux system name and
  checks placement after `project()` and before module subdirectories.
- Documentation/profile drift is constrained by linking profile statements to
  existing packaging/probe contracts and running their smoke tests.
- Rollback: revert docs, config, CMake guard, architecture-docs check and new
  capability test/records. Runtime and package behavior are otherwise
  unaffected.

## Verification

Acceptance requires `scripts/run-quality-gates.sh`, strict OpenSpec validation
(`openspec validate --specs --strict`, `--changes --strict`), packaging
contract and COM-free/COM/stub packaging smoke tests, both coverage tiers and
the sequential eight-cell Debug/Release/TSan/ASan × COM/COM-free matrix
(`scripts/run-test-matrix.sh -j 64`), plus `check_architecture_docs.py --root .`
and its self-test, `check_docs_links.py`, `gen_scenario_map.py --check`,
`check_ratchet.py`, `check_traceability.py` and `check_quality_gates_docs.py`.

No production C++ code, public header, API, wire/config schema, runtime
behavior, hot path, memory layout, allocation or latency changes: impact is
0 ns and 0 bytes. The only CMake behavior change is fail-fast rejection of
unsupported non-Linux hosts. Facts change by ADR/capability/scenario counts
only; module, header and source counts remain unchanged.
