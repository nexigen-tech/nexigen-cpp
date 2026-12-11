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

## What Changes

- Add a **definitions target**: `nexigen::app::definitions` (alias of
  `nexigen_app_definitions`), an `INTERFACE` library whose `INTERFACE` sources are the
  definitions unit (`src/app/application.cpp`, installed under
  `${CMAKE_INSTALL_LIBDIR}/nexigen/definitions/`). A consumer of a custom policy links this
  target; CMake compiles the definitions unit as part of the consumer's target, with the
  consumer's usage requirements. **No header includes a source file.**
- Delete `application_impl_definitions.hpp`. The documented escape hatch becomes one line in
  the consumer's build:
  ```cmake
  target_link_libraries(my_app PRIVATE nexigen::app nexigen::app::definitions)
  ```
- Move `application_impl.hpp` back to `app/detail/application_impl.hpp` and stop listing it
  in the public file set. It is installed only as **definitions support** (a separate file
  set, documented as "compiled by the definitions unit, not API"), because the definitions
  unit includes it.
- Update the in-repository examples (`ex_app_quickstart`, `ex_app_phm_heartbeat`) and the
  packaging consumer test (`tests/packaging/consumer/custom_policy.cpp`) to link the target
  instead of including the wrapper; add a packaging scenario that a custom-policy consumer
  builds from the installed package with the target and nothing else.
- Modify the `app/compile-surface` requirement that currently names the wrapper and the
  in-tree `../../../src/app/application.cpp` fallback.

Not changing: the built-in policy instantiations, the facade's public methods, all runtime
behavior, and the fact that a custom policy pays the template body cost (that is inherent to
compile-time policies; it now happens in a normal source file).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `app/compile-surface`: the requirement "A user-defined policy is supported through a
  documented definitions unit" is replaced. A custom policy is supported by linking the
  definitions target; no installed header includes a source file; the implementation header
  is definitions support, not API.

## Impact

- **Performance / latency / memory:** none at run time. The definitions unit already compiles
  the same template members; only the place where it is compiled changes (consumer's target
  instead of a textual include). The custom-policy TU still pays ~4.3 s, now as a named source.
- **Compile time:** unchanged for built-in policies; custom-policy consumers compile one extra
  source file that they previously compiled through a header, with the same content. The
  installed public set loses one header (`application_impl_definitions.hpp`) and one
  public implementation header (`application_impl.hpp` moves to definitions support).
- **Observability:** none. No runtime event, metric or log; no `OBS-*` scenario applies.
- **APIs / package:** a new exported target `nexigen::app::definitions`; the wrapper header is
  removed (it was added in the unreleased `split-application`, so no released consumer exists);
  the implementation header is no longer promised as API. Consumers on the custom-policy path
  change one `#include` into one `target_link_libraries`.
- **Code:** `src/app/CMakeLists.txt`, the root export list, `include/nexigen/app/` (wrapper
  removed, impl header back under `detail/`), `examples/app/*`, `tests/packaging/consumer/*`,
  `tests/app/compile_surface`.
- **Docs:** ADR (next free number), `docs/agents/architecture-rules.md` (a header never
  includes a source file; template definitions that cannot be compiled into the library are
  delivered as a target), `CHANGELOG.md`, `GLOSSARY`.

## Urgency

The wrapper and the promotions are still in `CHANGELOG.md` under **Unreleased**. Changing them
now is not a breaking change for any released consumer; after the next release it would be.
