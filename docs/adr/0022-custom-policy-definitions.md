# ADR 0022 — Custom policies are delivered as a definitions-support header

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/app/`, `src/app/`, `tests/packaging/`,
  `tests/app/compile_surface/`, `cmake/check_header_prints.py`,
  `openspec/specs/app/compile-surface/spec.md`, `openspec/specs/packaging/spec.md`
- **Change:** `openspec/changes/custom-policy-definitions`
- **Supersedes:** the custom-policy escape hatch in ADR 0018 (decision 5) and the
  custom-policy bullet in ADR 0020 (Consequences); the print rule in ADR 0018 is unchanged
- **Gate:** `nexigen_header_prints_gate` (`cmake/check_header_prints.py`,
  no header includes a `.cpp`/`.cc`/`.c`) and its
  `nexigen_header_prints_gate_selftest`; the package contract is checked by
  `tests/packaging/smoke_test.sh`.

## Context

`split-application` (ADR 0018) split `Application<Policy>` into a declaration
surface (`application.hpp`), runtime state (`application_impl.hpp`) and member
definitions (`src/app/application.cpp`). The four built-in policies are
instantiated explicitly by the library. A custom policy was supported by
including `application_impl_definitions.hpp`, a **public header that textually
includes a source file**:

```cpp
#if __has_include("application_impl.cpp")
#include "application_impl.cpp"
#else
#include "../../../src/app/application.cpp"
#endif
```

Two defects followed: a header depended on a `.cpp` whose location changed
between the source tree and the package (with a `../../../` fallback that
escapes `include/`), and `application_impl.hpp` had to be promoted to public API
to host the wrapper, even though its only consumer is the definitions unit.

The obvious replacement — an `INTERFACE` target whose `INTERFACE_SOURCES` is
`src/app/application.cpp` — was implemented and measured. It does not work:
`Application<Policy>` is a class template, and an interface source is compiled as
a **separate object file of the consumer target**. That object never sees the
consumer's `Policy`, and the consumer's translation unit still sees only
declarations:

```
examples/app/ex_app_quickstart.cpp: error: 'Application<Policy>::create(...)'
used but never defined [-Werror]
```

Template definitions must be visible in the instantiating translation unit. No
object file, `INTERFACE` source or force-include can replace that without
recompiling the definitions into every translation unit.

## Decision

1. **The definitions live in a header.** The 31 member definitions move from
   `src/app/application.cpp` to
   `include/nexigen/app/detail/application_impl_definitions.hpp`. A custom
   policy includes it in the one translation unit that instantiates
   `Application<CustomPolicy>`. `src/app/application.cpp` includes the same
   header; the built-in policy units keep including `application.cpp`, so their
   compiled home is unchanged.
2. **The wrapper is deleted.** `application_impl_definitions.hpp` at the public
   path is removed. It was introduced in `split-application`, still under
   `CHANGELOG.md` → **Unreleased**, so no released consumer exists. The
   changelog names the replacement include.
3. **The implementation header leaves the public set.** `application_impl.hpp`
   returns to `include/nexigen/app/detail/`. It and the definitions header are
   listed as **internal sources** of `nexigen_app` and installed explicitly as
   definitions support; they are not in the public `FILE_SET HEADERS`, so the
   package's public surface and its budget do not count them.
4. **No header includes a source file.** `cmake/check_header_prints.py` fails
   when a header under `include/` includes a `.cpp`, `.cc` or `.c`. The gate has
   a self-test fixture; the tree passes.
5. **Packaging names the exception.** `packaging` said a `detail/` header is
   never installed. Exactly the two definitions-support headers are now
   installed under `app/detail/`; `smoke_test.sh` accepts those two and still
   fails every other `detail/` path and every source file under `include/`. The
   old `nexigen/app/application_impl.cpp` install is removed.

*Rejected:* keep the wrapper as a `.inc` (keeps a header including a source and
the `../../../` fallback); ship a precompiled object (policy-dependent);
force-include the source with `-include` (GCC/Clang only, recompiles the
definitions in every consumer TU); a policy-erased facade (out of scope, changes
telemetry type selection).

## Measured compile time

`examples/app/ex_app_quickstart.cpp` (custom `Iceoryx2Policy` tag), same GCC
15.2.0 flags as `build-release-com/compile_commands.json`, PCH included, no
ccache, `/usr/bin/time`, six runs each:

| Mechanism | Min | Median | Runs (s) |
|---|---:|---:|---|
| Before: wrapper includes `src/app/application.cpp` | 8.28 s | 8.65 s | 8.48, 8.28, 8.81, 8.83, 9.06, 8.57 |
| After: include `app/detail/application_impl_definitions.hpp` | 8.64 s | 9.16 s | 9.22, 9.35, 8.73, 9.30, 9.02, 8.64 |

The ranges overlap (after 8.64–9.35, before 8.28–9.06); the min ratio is 1.04
and the median ratio 1.06. The compiled content is byte-for-byte the same
template body, so the difference is machine/run noise, not a regression. The
deterministic claim: the custom-policy TU compiles the same definitions it
compiled before, now as a named header include.

## Consequences

- A custom policy is `#include <nexigen/app/detail/application_impl_definitions.hpp>`
  in one TU; omitting it fails the build ("used but never defined" under
  `-Werror`, otherwise an undefined-reference link error). The negative CTest
  probe asserts this.
- The installed public header count drops from 568 to 566; the two
  definitions-support headers are installed under `app/detail/` and excluded
  from the public self-containment glob and the budget.
- `nexigen/app/application_impl.cpp` is no longer installed. No header names a
  source file, so coverage counters and include-graph tools see a normal tree.
- The widest header in the repository is still installed, but only as
  definitions support, not as a supported API. A future opaque-handle or
  policy-erased facade can remove it; this ADR does not promise it either way.
- Rollback: restore the wrapper and the public impl path; no runtime change.
