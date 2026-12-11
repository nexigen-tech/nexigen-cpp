# Design

## Context

See `proposal.md`. Constraints and facts that shape the approach:

- `Application<Policy>` is a class template. Its member definitions cannot live in the library
  archive unless every policy is known at library build time; the four built-ins are
  instantiated explicitly (ADR 0018), a custom policy needs the definitions in its own TU.
- Today the definitions reach the consumer as a header that includes `src/app/application.cpp`
  (installed as `nexigen/app/application_impl.cpp`). All 31 definitions are members of the
  class template, so multiple TUs including it are ODR-safe, but the textual include is still a
  source-inside-a-header.
- `cmake_minimum_required(VERSION 3.25)`; `target_sources(<tgt> INTERFACE <file>)` has been
  supported since 3.19 and compiles the file as part of the consuming target.
- The package already installs the definitions unit once (`src/app/application.cpp` →
  `nexigen/app/application_impl.cpp`); that install moves from `include/` to the library
  directory so it is clearly not a header.
- `tests/packaging/consumer/` already has a custom-policy consumer; it is the acceptance test.

## Goals / Non-Goals

**Goals:**

- No header includes a source file.
- A custom policy is one `target_link_libraries` line on a documented target.
- The implementation header leaves the public API set.
- Identical runtime behavior and identical built-in instantiation.

**Non-Goals:**

- Supporting custom policies without recompiling the definitions (that is a policy-erased
  facade, a separate redesign).
- Changing the facade's methods, the policy concept, or the built-in policies.
- Removing `Application<Policy>` as a template.

## Decisions

### D1. `nexigen::app::definitions` as an INTERFACE target with interface sources

```cmake
add_library(nexigen_app_definitions INTERFACE)
add_library(nexigen::app::definitions ALIAS nexigen_app_definitions)
target_link_libraries(nexigen_app_definitions INTERFACE nexigen_app)
target_sources(nexigen_app_definitions INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/application.cpp>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_LIBDIR}/nexigen/definitions/application_impl.cpp>")
```

and the file is installed there:

```cmake
install(FILES application.cpp DESTINATION "${CMAKE_INSTALL_LIBDIR}/nexigen/definitions"
        RENAME application_impl.cpp)
```

`nexigen::app::definitions` is added to the export set. A consumer that links it gets the unit
compiled with its own flags and usage requirements, exactly as if it had added the file to its
own sources — without any header-level include.

*Alternative:* keep the wrapper and rename it `.inc`, documenting "include once". Rejected: it
keeps a header including a source, keeps the `../../../` fallback, and keeps the path problem.
*Alternative:* ship a precompiled object. Rejected: template definitions are policy-dependent.

### D2. The implementation header becomes definitions support

`application_impl.hpp` returns to `include/nexigen/app/detail/`, and the definitions unit
includes `nexigen/app/detail/application_impl.hpp`. Because the unit is compiled by the
consumer, that header must be present in the installed tree; it goes into a
**definitions-support file set** (installed, documented as "compiled by the definitions unit,
not API"). The public header file set no longer lists it, so the package's public surface and
its budget do not count it.

*Trade-off:* the file is still installed; "not API" is a documentation and file-set statement,
not a removal. A future opaque-handle redesign could remove it entirely.

### D3. The wrapper is deleted, not deprecated

`application_impl_definitions.hpp` was introduced in `split-application`, which is still under
`CHANGELOG.md` → **Unreleased**. Deleting it now breaks no released consumer. The changelog
entry lists the replacement (`target_link_libraries(... nexigen::app::definitions)`).

### D4. The packaging consumer is the acceptance test

`tests/packaging/consumer/custom_policy.cpp` stops including the wrapper and the consumer
`CMakeLists.txt` links `nexigen::app::definitions`. `smoke_test.sh` builds it against the
installed prefix, so a broken install of the definitions unit fails the packaging test rather
than a user's build. The test also asserts that no installed header names a `.cpp`.

### D5. Header-includes-source becomes a gate

`cmake/check_header_prints.py` is the natural place to extend, or a two-line addition to
`check_layering.py`: fail when a header under `include/` has an `#include` whose name ends in
`.cpp`, `.cc` or `.c`. Cheap, and it prevents the pattern from returning anywhere.

## Risks / Trade-offs

- **[INTERFACE sources in the installed export]** → the export file must carry an absolute
  path; the task verifies the generated `nexigenTargets.cmake` and the packaging smoke test
  compiles the unit from the installed prefix.
- **[The consumer's target now compiles an extra source]** → intended; it is the same code as
  before, now visible to build tools and coverage.
- **[Two consumers linking definitions in one project compile it twice]** → each target gets
  the unit once; that is CMake's normal per-target semantics and is cheaper than a shared
  object with unknown policy instantiations.
- **[Deleting the wrapper breaks an unreleased in-repo user]** → the examples and the consumer
  test are updated in the same change; a repository-wide grep for the wrapper is part of the
  task.
- **[Definitions-support header is still installed]** → documented and excluded from the
  public budget; a follow-up can make the handle opaque.

## Migration Plan

1. Add the target, install rule and export; keep the wrapper for one commit.
2. Switch examples and the packaging consumer to the target; verify.
3. Delete the wrapper, move the impl header to `detail/`, update the file sets.
4. Extend the header-include gate; re-measure the installed set.
5. Write the ADR, update the changelog and the spec (this delta).
6. Rollback: the wrapper returns, the target is deleted; no runtime code changes.

## Open Questions

- Whether a policy-erased facade (`ApplicationAny` over a cold-path vtable) should replace the
  custom-policy escape hatch entirely. It would let the impl header disappear from the package
  but changes how telemetry types are selected; out of scope here.
- Whether the definitions unit should be an `OBJECT` library in the consumer project instead of
  INTERFACE sources, for projects that want it compiled once for several targets. Kept as a
  documented alternative; INTERFACE sources are the simpler default.
