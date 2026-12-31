# Platform support and build profiles

This page is the canonical contract for the hosts, toolchains and build
profiles supported by `nexigen-cpp`. The decision record is
[ADR 0141](adr/0141-platform-support-and-build-profiles.md); packaging details
remain owned by [packaging](../openspec/specs/packaging/spec.md),
[ADR 0136](adr/0136-com-transport-backend-seam.md) and
[ADR 0140](adr/0140-bundle-iceoryx2-private-config.md).

## Platform support tiers

| Tier | Platform | Status and guarantees |
|---|---|---|
| **Tier 1** | **Linux x86-64** | The only supported, verified platform. CI baseline: Ubuntu 24.04 runner / `gcc:15` container. Production target: Ubuntu 26.04 LTS. Only Linux x86-64 carries CI, latency, ABI and package verification. |
| **Tier 2 — experimental** | **Linux ARM64** | May compile through generic fallbacks (for example `Timestamp::now()` in `include/nexigen/chrono/timestamp.hpp` when x86 `__rdtsc` is unavailable, and the aarch64 CRC32C path in `src/recorder/crc32c_fast.hpp`). **No CI, latency, ABI, performance or package guarantees.** Experimental status does not block code that happens to port. |
| **Unsupported** | Windows, macOS, BSD and other POSIX systems | Not supported. Configuring a non-Linux `CMAKE_SYSTEM_NAME` fails closed immediately after `project(...)` with a diagnostic naming Linux-only support and the Tier 1 / Tier 2 split. |

The implementation uses Linux/POSIX interfaces (epoll, signalfd, inotify,
procfs, cgroup v2, `pthread_setaffinity_np`, `CLOCK_MONOTONIC_RAW`, Linux
capability/watchdog/PTP/perf/bpf headers); the configure guard exists to turn a
late compile failure into an explicit platform error.

## Toolchain baseline

| Item | Requirement |
|---|---|
| Language standard | C++23 (`-std=c++23`), no compiler extensions |
| Compilers | GCC 15.2+ or Clang 18+ with a C++23-capable libstdc++ (`std::expected` is required) |
| Build system | CMake 3.28+ with Ninja or Make |
| Scripting | Python 3 for quality gates and `nexigen-observe` asset embedding |
| Rust / cargo | Required **only at producer time** for the Full COM profile (pinned iceoryx2 fetch); not required for Base/COM-free or Seam/stub, and not required to consume an installed Full COM package |

The CI runner/container and Clang/Rust versions are the tested/ranged baseline;
pinning exact toolchain versions is outside this contract. x86-64-specific
fast paths (TSC stamps, CRC32C) have generic fallbacks on Tier 2.

## Build profiles

| Profile | CMake selection | Guarantees and verification |
|---|---|---|
| **Base / COM-free** | `NEXIGEN_ENABLE_COM=OFF` (**default**, supported base profile) | No Rust/iceoryx2; `-fno-exceptions -fno-rtti`. Base libraries plus `nexigen-export` when tools are enabled and opt-in `nexigen-probe`; COM-only modules (`com`, `phm`, `sm`, `synchro`, COM adapters), infrastructure daemons (`nexigen-exec`, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, `nexigen-phmd`), viewers, `nexigen-observe` and `nexigen-metrics-bridge` are absent. The installed package omits COM-facing headers and the eight `com_only` definitions-support headers while keeping the four `both` rows from `cmake/definitions-support.tsv`. Verified by the four COM-free cells in `quality/test-matrix.tsv`, the `coverage` tier and COM-free packaging smoke. |
| **Full / COM + iceoryx2** | `NEXIGEN_ENABLE_COM=ON`, `NEXIGEN_COM_BACKEND=iceoryx2` (**default backend**) | All 18 modules and enabled COM tools/viewers; `-fno-exceptions -frtti` build-mode-wide (ADR 0048). **Producer:** needs Rust/cargo and the pinned iceoryx2 fetch. **Consumer:** the installed package is self-contained — it bundles the private archives and licenses under `<prefix>/<libdir>/nexigen/private/` and `<prefix>/share/doc/nexigen/third-party/iceoryx2/`, defines `nexigen::_com_backend_iceoryx2`, and never requires Rust, an iceoryx2 installation or `find_dependency(iceoryx2-cxx)` (ADR 0140). Verified by the four COM cells, the `coverage-com` tier and COM packaging smoke; ns-class latency gates are meaningful only on dedicated hardware. |
| **Seam / stub** | `NEXIGEN_ENABLE_COM=ON`, `NEXIGEN_COM_BACKEND=stub` | **Non-production, test-only, fail-closed** in-process seam smoke. No Rust/iceoryx2 and no iceoryx2 artifacts; packaging contract/stub smoke only. Explicitly absent from production matrix cells and release artifacts and never claimed as a release profile. |

### Producer versus consumer Rust/iceoryx2 distinction

Rust/cargo and the pinned iceoryx2 source are **build-producer** requirements
of the Full profile only. A COM-free or stub build never fetches iceoryx2. Once
a Full iceoryx2 package is installed, a downstream CMake consumer resolves the
two private bundled static archives through the nexigen-owned
`nexigen::_com_backend_iceoryx2` target; it needs no Rust toolchain, no
`iceoryx2-cxx` CMake package and no iceoryx2 headers (ADR 0140). Public
`nexigen::com` headers are transport-free and identical across backends
(ADR 0136).

## Orthogonal feature options

These options layer on top of a profile; they are not platform profiles:

- Build content: `NEXIGEN_BUILD_TOOLS`, `NEXIGEN_BUILD_TESTS`,
  `NEXIGEN_BUILD_EXAMPLES`, `NEXIGEN_BUILD_STORAGE_BENCHMARKS`,
  `NEXIGEN_BUILD_FUZZERS`.
- COM-side tools: `NEXIGEN_BUILD_PROBE` (privileged read-only L2 probe, default
  OFF, requires tools), `NEXIGEN_BUILD_BRIDGE` (Linux + COM + tools, default
  ON), `NEXIGEN_BUILD_OBSERVE` (Linux + COM + tools, default ON), and the
  viewers `NEXIGEN_BUILD_LOGVIEW` / `NEXIGEN_BUILD_CANVIEW` /
  `NEXIGEN_BUILD_VIDEOVIEW` with their `*_GUI` switches (GUI needs X11/OpenGL;
  headless mode is supported).
- Output and verification: `NEXIGEN_ENABLE_MCAP` (only `nexigen-export`,
  never `nexigen_recorder`), `NEXIGEN_ENABLE_ASAN` / `NEXIGEN_ENABLE_TSAN`
  (mutually exclusive), `NEXIGEN_ENABLE_COVERAGE`, `NEXIGEN_NATIVE_ARCH`
  (host-specific tuning in Release), `NEXIGEN_STRICT_LATENCY_TESTS`,
  `NEXIGEN_ENABLE_FAULT_INJECTION`.

## Runtime prerequisites

Build support does not imply runtime availability. Optional features require
host facilities that must be provisioned separately:

- cgroup v2 mounted for execution-manager resource accounting and limits;
- `vcan` kernel module/interfaces for virtual CAN and CANopen tools;
- `/dev/watchdog` for the PHM hardware watchdog;
- `/dev/shm` and POSIX shared memory for iceoryx2 COM transport and the
  `/nexigen-timebase` segment;
- Linux capabilities (`CAP_BPF`, `CAP_PERFMON`, `CAP_SYS_ADMIN`,
  `CAP_SYS_PTRACE`) for the opt-in privileged read-only `nexigen-probe`;
- X11/OpenGL development packages and a display server for GUI viewers (or
  `*_GUI=OFF` for headless builds);
- OpenSSL 3 for optional TLS in `nexigen-observe` HTTP (auto-detected; builds
  without it report TLS unavailable);
- kernel perf/BPF, resctrl and hardware devices for probe/bridge collection,
  as documented in `docs/architecture.md` and the tool guides.

## Verification summary

Tier 1 verification uses the eight sequential matrix cells in
`quality/test-matrix.tsv` (Debug/Release/TSan/ASan × COM/COM-free), both
coverage tiers (`scripts/validate.sh --tier coverage` and
`--tier coverage-com`), the static quality gates and packaging smoke for the
COM-free, COM iceoryx2 and stub profiles. The Linux-only configure guard and
the synchronized module map are checked by
`tests/quality/platform_support_test.py` and
`cmake/check_architecture_docs.py`.
