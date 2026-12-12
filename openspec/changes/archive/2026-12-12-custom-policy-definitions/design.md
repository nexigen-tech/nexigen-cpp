# Design

## Context

See `proposal.md`. Constraints and facts that shape the approach:

- `Application<Policy>` is a class template. Its member definitions cannot live in the library
  archive unless every policy is known at library build time; the four built-ins are
  instantiated explicitly (ADR 0018), a custom policy needs the definitions **visible in its
  own translation unit**.
- Today the definitions reach the consumer as a header that includes `src/app/application.cpp`
  (installed as `nexigen/app/application_impl.cpp`). All 31 definitions are members of the
  class template, so multiple TUs including them are ODR-safe, but the textual include is
  still a source-inside-a-header.
- An `INTERFACE` source (`target_sources(tgt INTERFACE <file>)`) is compiled as a **separate
  object file** of the consuming target. That object never sees the consumer's `Policy`, and
  the consumer's TU still sees only declarations. The build fails at compile time with
  "used but never defined". Interface sources therefore cannot deliver these definitions.
- The package already installs the definitions unit once; that install is removed, and the
  header is installed instead.
- `tests/packaging/consumer/` already has a custom-policy consumer; it is the acceptance test.

## Goals / Non-Goals

**Goals:**

- No header includes a source file.
- A custom policy is one documented `#include` of a definitions header.
- The implementation header leaves the public API set.
- Identical runtime behavior and identical built-in instantiation.

**Non-Goals:**

- Supporting custom policies without including the definitions (that is a policy-erased
  facade, a separate redesign).
- Changing the facade's methods, the policy concept, or the built-in policies.
- Removing `Application<Policy>` as a template.

## Decisions

### D1. A definitions-support header carries the member definitions

```cpp
// include/nexigen/app/detail/application_impl_definitions.hpp
#pragma once
#include <nexigen/app/application_templates.hpp>
#include <nexigen/app/detail/application_impl.hpp>

namespace nexigen::app {
template <class Policy> core::Result<...> Application<Policy>::create(...) { ... }
// ... 31 member definitions ...
}
```

`src/app/application.cpp` keeps its role as the named compiled unit and becomes:

```cpp
#include <nexigen/app/detail/application_impl_definitions.hpp>
```

The built-in policy units already do `#include "application.cpp"`, so they pick up the
definitions through the same chain and need no change. A custom-policy consumer includes
`<nexigen/app/detail/application_impl_definitions.hpp>` in the one TU that instantiates
`Application<CustomPolicy>`.

*Alternative:* keep the wrapper and rename it `.inc`. Rejected: it keeps a header including a
source and the `../../../` fallback.
*Alternative:* ship a precompiled object or an `INTERFACE` source. Rejected: template
definitions are policy-dependent and invisible to a separately compiled TU (measured: the
example target compiled `application.cpp.o` and still failed with "used but never defined").
*Alternative:* force-include the source with `-include`. Rejected: GCC/Clang only, and it
recompiles the definitions in every consumer TU.

### D2. The definitions and implementation headers are definitions support

`application_impl.hpp` returns to `include/nexigen/app/detail/`, and the definitions header
includes it. Both are listed as **internal sources** of `nexigen_app` and installed
explicitly (CMake file sets support only `HEADERS` and `CXX_MODULES`, so there is no custom
definitions-support file-set type). They are not part of the public `FILE_SET HEADERS`, so
the package's public surface and its budget do not count them.

*Trade-off:* the headers are still installed; "not API" is a documentation and file-set
statement, not a removal. A future opaque-handle redesign could remove them entirely.

### D3. The wrapper is deleted, not deprecated

`application_impl_definitions.hpp` was introduced in `split-application`, which is still under
`CHANGELOG.md` → **Unreleased**. Deleting it now breaks no released consumer. The changelog
entry lists the replacement (`#include <nexigen/app/detail/application_impl_definitions.hpp>`).

### D4. The packaging consumer is the acceptance test

`tests/packaging/consumer/custom_policy.cpp` stops including the wrapper and includes the
definitions header. `smoke_test.sh` builds it against the installed prefix, so a broken
install of the definitions-support headers fails the packaging test rather than a user's
build. The test also asserts that the two definitions-support headers exist, that no other
`detail/` path is installed, and that no installed header names a `.cpp`.

### D5. Header-includes-source becomes a gate

`cmake/check_header_prints.py` is extended: fail when a header under `include/` has an
`#include` whose name ends in `.cpp`, `.cc` or `.c`. Cheap, and it prevents the pattern from
returning anywhere.

### D6. `packaging` gains the definitions-support exception

The package contract "a `detail/` header is never installed" was absolute. Two headers are now
installed as definitions support, so the packaging requirement and its smoke test name them
explicitly: exactly `nexigen/app/detail/application_impl.hpp` and
`nexigen/app/detail/application_impl_definitions.hpp` may be installed under `detail/`; every
other `detail/` path still fails.

## Risks / Trade-offs

- **[Still installed, still the widest header]** → excluded from the public set and its
  budget; documented as definitions support. A follow-up can make the handle opaque.
- **[The consumer's TU still pays the template body cost]** → intended; it is the same code
  as before, now legal and visible to build tools.
- **[Deleting the wrapper breaks an unreleased in-repo user]** → the examples and the consumer
  test are updated in the same change; a repository-wide grep for the wrapper is part of the
  task.
- **[Public-header self-containment test sees definitions support]** → the smoke test
  excludes the definitions-support directory from the public glob and checks the two files
  separately.

## Migration Plan

1. Move the definitions into the new header; make `application.cpp` include it. Built-in and
   custom consumers keep working.
2. Switch examples and the packaging consumer to the definitions header.
3. Delete the wrapper, move the impl header to `detail/`, list both headers as internal
   sources of `nexigen_app` and add the explicit install rule; update the packaging test.
4. Extend the header-include gate; re-measure.
5. Write the ADR, update the changelog and the two spec deltas.
6. Rollback: the wrapper returns, the definitions header is deleted; no runtime code changes.

## Open Questions

- Whether a policy-erased facade (`ApplicationAny` over a cold-path vtable) should replace the
  custom-policy escape hatch entirely. It would let the definitions and impl headers disappear
  from the package but changes how telemetry types are selected; out of scope here.
