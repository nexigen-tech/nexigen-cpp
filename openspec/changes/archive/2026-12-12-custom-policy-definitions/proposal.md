# Proposal

## Why

`split-application` (ADR 0018) reduced the facade's surface, but the custom-policy escape
hatch it shipped has two structural defects:

1. **A public header textually includes a source file.** `application_impl_definitions.hpp`
   contains `#if __has_include("application_impl.cpp") #include "application_impl.cpp" #else
   #include "../../../src/app/application.cpp" #endif`. The installed package ships
   `src/app/application.cpp` as `nexigen/app/application_impl.cpp` beside the wrapper, so a
   header depends on a `.cpp` whose location changes between the source tree and the package.
   Tools that reason about headers (coverage counters, linters, IDE include graphs, the
   `check_header_prints` scan) see a source file inside a header, and the `../../../` fallback
   is a path that escapes `include/`.
2. **The runtime implementation header is public API.** To make the above work,
   `app/detail/application_impl.hpp` was promoted to `app/application_impl.hpp` and added to
   the public file set. It is the widest header in the repository — **197 project headers,
   4.26 s standalone** — and it is installed as part of the supported surface, even though its
   only consumer is the definitions unit.

A consumer that writes a custom policy must today include a header that includes a `.cpp`,
and the package promises that header is API. That is a fragile contract for both sides.

`Application<Policy>` is a class template, so the member definitions must be visible in the
translation unit that instantiates it. An `INTERFACE` source compiled as a separate object of
the consumer target cannot provide them; the definitions have to arrive textually. The fix is
to ship them as a **definitions header**, not as a source-inside-a-header.

## What Changes

- Add **`include/nexigen/app/detail/application_impl_definitions.hpp`**: a definitions-support
  header carrying the member definitions that live in `src/app/application.cpp` today. A
  consumer includes it in the one translation unit that instantiates
  `Application<CustomPolicy>`. `src/app/application.cpp` becomes the named unit that includes
  this header, so the library build and the built-in policy instantiations are unchanged.
  **No header includes a source file.**
- Delete `application_impl_definitions.hpp`. The documented escape hatch becomes one
  `#include` of the definitions header (a header, not a `.cpp`).
- Move `application_impl.hpp` back to `app/detail/application_impl.hpp` and stop listing it
  in the public file set. It is installed only as **definitions support** (an internal source
  of `nexigen_app`, installed explicitly and documented as "included by the definitions
  header, not API"), together with the definitions header, because it includes it.
- Amend `packaging`: the package installs the two `app/detail/` definitions-support headers
  in addition to the public set, and installs no `.cpp`.
- Update the in-repository examples (`ex_app_quickstart`, `ex_app_phm_heartbeat`) and the
  packaging consumer test (`tests/packaging/consumer/custom_policy.cpp`) to include the
  definitions header instead of the wrapper; add a packaging scenario that a custom-policy
  consumer builds from the installed package with the header and nothing else.
- Modify the `app/compile-surface` requirement that currently names the wrapper and the
  in-tree `../../../src/app/application.cpp` fallback.

Not changing: the built-in policy instantiations, the facade's public methods, all runtime
behavior, and the fact that a custom policy pays the template body cost (that is inherent to
compile-time policies; it now happens in a normal include of a header).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `app/compile-surface`: the requirement "A user-defined policy is supported through a
  documented definitions unit" is replaced. A custom policy is supported by including the
  definitions header; no installed header includes a source file; the implementation header
  and the definitions header are definitions support, not API.
- `packaging`: "Installable header and library tree" now installs the two documented
  definitions-support headers under `app/detail/` and no `.cpp` at all.

## Impact

- **Performance / latency / memory:** none at run time. The definitions header contains the
  same template members; only their location changes.
- **Compile time:** unchanged for built-in policies (they already compile the same content).
  A custom-policy consumer compiles the same template body it compiled before, now as a named
  header include. The installed public set loses one header
  (`application_impl_definitions.hpp`) and one public implementation header
  (`application_impl.hpp` moves to definitions support).
- **Observability:** none. No runtime event, metric or log; no `OBS-*` scenario applies.
- **APIs / package:** the wrapper header is removed (it was added in the unreleased
  `split-application`, so no released consumer exists); the implementation header is no
  longer promised as API; the package gains a documented definitions-support exception for
  two `detail/` headers. Consumers on the custom-policy path change one `#include` path.
- **Code:** `src/app/application.cpp`, `include/nexigen/app/` (wrapper removed, impl header
  back under `detail/`, new definitions header), `examples/app/*`,
  `tests/packaging/consumer/*`, `tests/packaging/smoke_test.sh`,
  `tests/packaging/public_headers`, `tests/app/compile_surface`.
- **Docs:** ADR (next free number), `docs/agents/architecture-rules.md` (a header never
  includes a source file; template definitions that cannot be compiled into the library are
  delivered as a definitions-support header), `CHANGELOG.md`, `GLOSSARY`.

## Urgency

The wrapper and the promotions are still in `CHANGELOG.md` under **Unreleased**. Changing them
now is not a breaking change for any released consumer; after the next release it would be.
