# Proposal

## Why

The installed `nexigenConfig.cmake` for the iceoryx2 COM backend still calls
`find_dependency(iceoryx2-cxx)` and `nexigenTargets.cmake` exports
`$<LINK_ONLY:iceoryx2-cxx::static-lib-cxx>` because `nexigen_com` is a static
library. Consumers therefore need a resolvable external iceoryx2 CMake package
even though the public COM headers are already transport-free, and `cmake
--install` currently installs the whole iceoryx2 subproject surface (headers,
shared libraries, CMake configs and modules) as a side effect of FetchContent.

## What Changes

- Bundle the two private iceoryx2 static archives
  (`libiceoryx2_cxx.a` and `libiceoryx2_ffi_c.a`) under
  `<prefix>/<libdir>/nexigen/private/` for the default iceoryx2 COM backend,
  together with the iceoryx2 license and notice files under
  `share/doc/nexigen/third-party/iceoryx2/`.
- Stop installing iceoryx2 headers, shared libraries, CMake configs and
  CMake modules by loading iceoryx2 with `EXCLUDE_FROM_ALL`; install only the
  bundled private archives and licenses explicitly.
- Replace the exported `iceoryx2-cxx::static-lib-cxx` link reference with a
  nexigen-owned private imported interface target
  `nexigen::_com_backend_iceoryx2`, defined by the installed
  `nexigenConfig.cmake` before `nexigenTargets.cmake`, with absolute paths to
  the bundled archives and the required system/Threads link libraries.
- Remove `find_dependency(iceoryx2-cxx)` from the installed package config.
  The stub backend remains free of iceoryx2 targets and artifacts.
- Raise the documented and configured minimum CMake version from 3.25 to 3.28
  to use `FetchContent_Declare(... EXCLUDE_FROM_ALL)`.
- Update packaging and COM transport-backend specifications, packaging smoke
  and quality tests, configure baselines, architecture docs and a new ADR.

No public header, public C++ API, wire format, config schema, backend ABI,
runtime behavior, hot path, allocation profile or latency budget changes.
The installed static link set and total binary size are unchanged; only its
CMake resolution and installed artifact layout change.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `packaging`: the COM package with the iceoryx2 backend resolves its private
  bundled backend from the installed prefix without `find_package`/
  `find_dependency(iceoryx2-cxx)` and without installing public iceoryx2
  headers, shared libraries or CMake package files; private archives and
  license/notice files are installed explicitly.
- `com/transport-backend`: public consumers see no iceoryx2 include path and
  no external iceoryx2 CMake package; the compiled iceoryx2 backend remains
  privately linked through the nexigen-owned bundled target, while the stub
  backend still requires no iceoryx2 artifacts.

## Impact

- Affected code/config: `CMakeLists.txt`, `cmake/nexigenConfig.cmake.in`,
  `src/com/CMakeLists.txt`, packaging consumer/public-header CMake projects,
  packaging smoke and quality fixtures/tests, and the corresponding docs/ADR.
- Toolchain impact: project and packaging CMake projects require CMake 3.28+.
- Dependencies: iceoryx2 pin and version are unchanged; the same static
  archives are linked, only installed privately and resolved internally.
- No runtime, hot-path, latency, allocation or memory-layout impact; no ABI
  or public-surface change.
