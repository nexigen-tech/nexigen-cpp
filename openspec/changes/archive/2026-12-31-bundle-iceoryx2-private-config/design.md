# Design

## Context

See `proposal.md` for motivation. `nexigen_com` is a static library; when it
links `iceoryx2-cxx::static-lib-cxx` privately, CMake exports
`$<LINK_ONLY:iceoryx2-cxx::static-lib-cxx>` in `nexigenTargets.cmake` and the
installed `nexigenConfig.cmake` calls `find_dependency(iceoryx2-cxx)`.
`FetchContent_MakeAvailable(iceoryx2)` also adds iceoryx2's own install rules,
so `cmake --install` currently installs iceoryx2 headers, shared libraries,
CMake configs and CMake modules into the nexigen prefix.

The two link-time archives needed by `libnexigen_com.a` are
`libiceoryx2_cxx.a` (C++ binding) and `libiceoryx2_ffi_c.a` (Rust FFI
staticlib), followed by the Linux system libraries `dl`, `rt`, `m` and
`Threads::Threads` (the last also covers pthread). The iceoryx2-bb-cxx
dependency is header-only and is not needed by installed consumers because
installed nexigen headers are transport-free.

No concurrent/atomic component, memory layout, `alignas(64)` placement,
shard sizing or `std::memory_order` choice changes in this design.

## Goals / Non-Goals

**Goals:**

- Make the installed COM package resolve its iceoryx2 backend solely from
  artifacts inside the nexigen install prefix, with no `find_dependency` and
  no public iceoryx2 headers/CMake package files.
- Keep `nexigen::com` public headers, ABI, hot path and stub backend
  behavior unchanged.
- Keep the installed static link set functionally identical and verify the
  real consumer link through the packaging smoke test.

**Non-Goals:**

- No backend ABI freeze, runtime plugin loading, shared-library conversion or
  merged single-archive packaging.
- No change to the iceoryx2 pin/version, backend SPI or production matrix.
- No automatic cleanup of stale iceoryx2 files in pre-existing prefixes.

## Decisions

### D1. Raise the minimum CMake version to 3.28 and use `EXCLUDE_FROM_ALL`

Declare iceoryx2 with `FetchContent_Declare(iceoryx2 ... EXCLUDE_FROM_ALL)` so
its install rules are ignored when installing the parent project, while its
targets still build as dependencies of `nexigen_com`. Update
`cmake_minimum_required` in the root and packaging CMake projects to 3.28 and
update the documented CMake minimum in `docs/project-overview.md` and
`openspec/config.yaml`.

Alternatives rejected:
- `FetchContent_Populate` + `add_subdirectory(... EXCLUDE_FROM_ALL)` keeps
  CMake 3.25 but uses the deprecated single-argument populate path guarded by
  `CMP0169`; not worth the compatibility machinery.
- Leaving iceoryx2's install rules in place (A1-minimal) keeps public
  iceoryx2 headers/configs in the prefix and defeats the full A1 goal.

### D2. Build-tree private backend wrapper target

After `FetchContent_MakeAvailable(iceoryx2)` and only for the iceoryx2
backend, define an imported interface target
`nexigen::_com_backend_iceoryx2` whose `INTERFACE_LINK_LIBRARIES` is
`iceoryx2-cxx::static-lib-cxx`. `src/com/CMakeLists.txt` links
`nexigen_com` to that target with `PRIVATE` instead of naming the iceoryx2
target directly. The exported `nexigen::com` therefore records
`$<LINK_ONLY:nexigen::_com_backend_iceoryx2>`.

Alternatives rejected:
- Reusing the `iceoryx2-cxx::static-lib-cxx` target name in the installed
  config leaks the foreign namespace and can collide with a consumer's own
  iceoryx2 package.
- Exporting an actual nexigen library target would add an installed target
  and surface that is not needed; an imported interface target is enough.

The `nexigen::` name is intentionally namespaced so the module link-graph
gate treats it as an external link target (the parser only tracks bare
`nexigen_*` targets), and it does not appear in `cmake/link-targets.tsv`.

### D3. Install layout for private artifacts

For the iceoryx2 backend, install exactly:

- `$<TARGET_FILE:iceoryx2-cxx::static-lib-cxx>` as
  `<libdir>/nexigen/private/libiceoryx2_cxx.a`;
- the Rust FFI staticlib as
  `<libdir>/nexigen/private/libiceoryx2_ffi_c.a`;
- the iceoryx2 root/c/cxx `LICENSE-APACHE`, `LICENSE-MIT` and `NOTICE.md`
  files under `<datadir>/doc/nexigen/third-party/iceoryx2/` (separate
  subdirectories per component where names collide).

The Rust archive path is resolved at configure time from the iceoryx2 build
interface/byproduct location (failing configure if the archive cannot be
located) rather than hard-coding a build-type directory in the config
template. No iceoryx2 headers, `.so` files, CMake configs or CMake modules
are installed. The stub backend installs none of these.

Keeping the original archive basenames in a private subdirectory preserves
provenance and SBOM/license traceability while keeping them out of the
ordinary `lib/` search path.

### D4. Installed package config defines the bundled backend target

`cmake/nexigenConfig.cmake.in` replaces the
`@NEXIGEN_CONFIG_COM_DEPENDENCY@` substitution with a generated block emitted
only for the iceoryx2 backend. The block defines
`nexigen::_com_backend_iceoryx2` as an `INTERFACE IMPORTED` target before
`include(nexigenTargets.cmake)`, with `INTERFACE_LINK_LIBRARIES` pointing to
the two absolute archive paths under `${PACKAGE_PREFIX_DIR}/<libdir>/nexigen/private/`
in link order, followed by `${CMAKE_DL_LIBS}`, `rt`, `m` and
`Threads::Threads`. `configure_package_config_file` uses
`PATH_VARS CMAKE_INSTALL_LIBDIR` (and `CMAKE_INSTALL_DATAROOTDIR` if needed)
so the prefix stays relocatable.

The stub package emits an empty block: no private target, no iceoryx2
dependency, no bundled archives. `find_dependency(Threads)` and
`find_dependency(nlohmann_json 3.12.0 EXACT)` remain before target
definitions.

### D5. Packaging and quality verification

- `tests/packaging/smoke_test.sh` flips its iceoryx2 expectation from
  requiring `find_dependency(iceoryx2-cxx)` to requiring its absence and the
  presence of the private archives/license files; it verifies no public
  iceoryx2 headers/shared libraries/CMake package files are installed and
  builds/links/runs the consumer with `iceoryx2-cxx` disabled from
  `find_package`. The stub path verifies no bundled backend target/artifacts.
- `tests/quality/com_transport_backend_test.py` updates the source link
  assertion to the nexigen-owned wrapper target; the configure baseline
  fixture is regenerated.
- New spec scenarios are annotated at their real assertions so the packaging
  and `com/transport-backend` traceability rows stay fully bound; scenario
  map/risk/ratchet and generated quality-gates summary are refreshed by the
  normal gates.
- A new accepted ADR records this decision and the remaining static-link
  trade-off; architecture rules, architecture docs, project brief/overview,
  README, AGENTS and CHANGELOG are updated.

## Risks / Trade-offs

- **Static link order/system libraries** → The installed interface target
  lists `libiceoryx2_cxx.a`, `libiceoryx2_ffi_c.a`, `dl`, `rt`, `m` and
  `Threads::Threads` in the original iceoryx2 order; the packaging consumer
  link/run test exercises real `iox2_*` symbol resolution.
- **Rust FFI archive path varies by build configuration or byproduct** →
  Resolve it at configure time from the iceoryx2 build interface and fail
  configure if missing; do not hard-code `rust/native/release` in the config
  template.
- **Stale files remain in an old install prefix** → Document that consumers
  install into a fresh prefix or remove old `iceoryx2-*` files; install rules
  only control new installs.
- **Consumer also links another iceoryx2 version** → Private archives live
  under `nexigen/private/` and the target namespace is nexigen-owned, but
  static symbol conflicts with a second linked iceoryx2 remain possible;
  documented as a static-packaging trade-off.
- **CMake 3.25 users cannot configure** → Explicit minimum bump to 3.28 and
  documentation update; CI `ubuntu-24.04` already provides CMake 3.28.
- **No hot-path or ABI benefit expected** → The change is install/config-only;
  no latency or allocation claim changes.

## Migration Plan

1. Implement CMake wrapper target, `EXCLUDE_FROM_ALL` fetch, private archive
   and license install rules, and generated config block.
2. Update packaging smoke, consumer/public-header CMake minimums, quality
   tests and configure baseline fixture.
3. Update specs, ADR, architecture/quality docs, AGENTS, README, CHANGELOG
   and generated facts/traceability through the normal gates.
4. Verify fresh-prefix `cmake --install` in both iceoryx2 and stub modes,
   packaging smoke, static gates, targeted tests, then the required matrix
   and coverage tiers.
5. Rollback: revert the change; existing static archives and public headers
   are unchanged, so consumers can reinstall the previous package config.

## Open Questions

None.
