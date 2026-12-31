# Proposal

## Why

The repository is Linux-only in code and packaging, but `openspec/config.yaml`
still calls the project "cross-platform", maps only 7 of 18 modules, and leaves
the supported platform tiers, toolchain baseline and build profiles implicit.
`docs/project-brief.md` also claims unverified x86-64/ARM64 support and contains
stale profile claims, while non-Linux configurations fail only during
compilation instead of at configure time. This ambiguity obscures what COM-free
and COM builds actually guarantee and makes the test/packaging matrix harder to
reason about.

## What Changes

- Add an accepted ADR for platform support and build profiles plus a canonical
  `docs/platform-support.md` reference that defines:
  - **Tier 1:** Linux x86-64 (Ubuntu 24.04 CI baseline, Ubuntu 26.04 LTS
    production target; GCC 15.2+ and Clang 18+ with C++23 libstdc++,
    CMake 3.28+, Ninja/Make; Python 3 for gates/asset embedding).
  - **Tier 2 / experimental:** Linux ARM64 (no CI, latency, ABI or package
    guarantees; x86-specific TSC fast paths have fallbacks only).
  - **Unsupported:** non-Linux platforms (Windows, macOS, BSD, other POSIX).
  - **Build profiles:** Base / COM-free (`NEXIGEN_ENABLE_COM=OFF`, default and
    supported base profile; no Rust/iceoryx2, `-fno-rtti`), Full / COM +
    iceoryx2 (`NEXIGEN_ENABLE_COM=ON`, producer requires Rust/cargo, `-frtti`,
    self-contained installed package needs no Rust/iceoryx2 package), and Seam
    / stub (`NEXIGEN_COM_BACKEND=stub`, non-production test-only smoke).
  - Orthogonal feature options (tools, probe, observe, bridge, viewers, MCAP,
    sanitizers/coverage) and runtime prerequisites (cgroup v2, vcan,
    `/dev/watchdog`, `/dev/shm`, capabilities, OpenGL/X11, OpenSSL).
- Add an early `FATAL_ERROR` in root `CMakeLists.txt` when
  `CMAKE_SYSTEM_NAME` is not Linux, naming the Linux-only contract and the
  Tier 1/Tier 2 split. Supported Linux configurations are unchanged.
- Update `openspec/config.yaml`: remove "cross-platform", state the Tier 1/Tier
  2 and build-profile context, and include the complete 18-module namespace/
  directory map while preserving all existing mandated markers.
- Extend `cmake/check_architecture_docs.py` with a compiler-free
  platform-config check: the `openspec/config.yaml` module map must exactly
  equal the 18 modules in `cmake/layering.tsv`, with malformed, missing, extra
  or duplicate rows rejected, and the `cross-platform` token rejected; add
  self-test/fixture coverage.
- Update active documentation (`README.md`, `docs/architecture.md`,
  `docs/project-overview*.md`, `docs/project-brief.md`, `AGENTS.md`,
  `docs/agents/quality-gates.md`, `CHANGELOG.md`) to link the platform contract
  and correct stale statements (unverified ARM64, COM-free `chronod`, stale
  CTest counts).
- Add capability `quality/platform-support` with bound scenario tests and
  traceability/quality-summary records.

## Capabilities

### New Capabilities

- `quality/platform-support`: defines platform support tiers, build-profile
  guarantees, the fail-closed non-Linux configure contract, and synchronized
  platform/module configuration checked by the architecture-docs gate.

### Modified Capabilities

None — existing `packaging`, `com/transport-backend`, `quality/definition-of-done`
and tool specs already define COM-free/COM/stub behavior; this change documents
and mechanically anchors the platform/profile contract without changing those
requirements.

## Impact

- Affected: `CMakeLists.txt`, `cmake/check_architecture_docs.py`,
  `openspec/config.yaml`, new `docs/platform-support.md` and ADR 0141,
  documentation pages above, quality tests/fixtures, traceability and facts
  closeout records.
- No production C++ code, public headers, APIs, wire/config schemas, runtime
  behavior, hot path, allocation or latency change (0 ns, 0 bytes). The only
  CMake behavior change is a fail-fast error on unsupported non-Linux hosts.
- Facts change by ADR/capability/scenario counts only on closeout; module,
  header and source counts remain unchanged.
