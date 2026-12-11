# Proposal

## Why

The module layering gate (ADR 0015, `cmake/check_layering.py`) reads `#include`
lines. Nothing reads the CMake link graph, and the two have drifted. All modules
share one `include/` root, so a header that includes another module's header
compiles whether or not the owning target links that module. The mismatch is
invisible in the build and shows up only for consumers of the installed package
(`find_package(nexigen)` exports the link graph exactly as declared) or at a final
link step.

A read-only scan of the current tree (`include/` and `src/` against every
`target_link_libraries(nexigen_* ...)` in `CMakeLists.txt`, 2026-12-10) finds
**12 module pairs, 91 include lines**, whose includes have no declared link:

| Module | Includes without a link to | Lines | Note |
|---|---|---:|---|
| `exec`, `sm`, `phm`, `app`, `hub` | `contracts` | 61 | `nexigen_contracts` exists and nothing links it |
| `app` | `com` (13), `phm` (2) | 15 | `application.hpp` is a template over a COM-using policy |
| `recorder` | `com` | 10 | `recorder/video_drain.hpp`, against the documented rule that `recorder` does not touch COM |
| `recorder` | `logging`, `tracing` (src) | 2 | `src/recorder/builtin_schemas.cpp` |
| `hw`, `synchro` | `recorder` | 3 | `recorder/schema_layout.hpp` |

and **4 declared links with no include evidence** (`canopen` → `chrono`, and
`nexigen_hw_can_com` → `logging`, `metrics`, `tracing`). Of the first group,
`contracts` is the one this project just created: ADR 0015 made it the shared
vocabulary and added the target, but no module links it, so the dependency that
the rank table now treats as the most important is the least declared.

Rank order is also unverified on the link side. The layering gate proves that no
file includes upward; it cannot prove that no target links upward. Today there is no
upward link (the scan finds none), but nothing keeps it so.

This is the first half of `per-module-cmake` (TODO): make the declared link graph
true and checked, without yet splitting `CMakeLists.txt` into per-module files.

## What Changes

- Add a **link-graph gate** (`cmake/check_link_graph.py`) that parses
  `target_link_libraries` calls, maps each `nexigen_*` target to a module, and
  checks, per module: (1) every module its `include/` files include is reachable
  through a propagating (`PUBLIC`/`INTERFACE`) link, (2) every module its `src/`
  files include is reachable through any link, (3) no declared link points to a
  module of equal or higher rank, (4) a declared direct link to a module that no
  file includes is reported. Violations that exist today go in a dated,
  shrink-only baseline (`cmake/link-graph-baseline.tsv`), exactly as for layering.
- Add `cmake/link-targets.tsv`: the explicit target → module map and the primary
  target of each module, so the mapping is data and an unmapped `nexigen_*` target
  fails the gate.
- Repair the declarations that have an obvious home, in the same change:
  - link `nexigen_contracts` `PUBLIC` from `exec`, `sm`, `phm` and `app`;
  - link `nexigen_recorder` from `nexigen_hw_can_com` and `nexigen_synchro`;
  - link `nexigen_logging` and `nexigen_tracing` `PRIVATE` from `nexigen_recorder`;
  - add `nexigen_recorder_com` (INTERFACE, COM gate) linking `nexigen_recorder` and
    `nexigen_com` for `video_drain.hpp`, the same pattern as `logging_com`,
    `metrics_com`, `tracing_com`, so the primary recorder target stays COM-free;
  - remove the four unused links after a green build proves they carry no symbol;
  - link `nexigen_com` and `nexigen_phm` `PUBLIC` from `nexigen_app` **inside the
    COM gate**, where `Application<Policy>` actually needs them, so the last two
    mismatches are repaired by declaration instead of deferred.
- Define the check's configuration model: it evaluates the include and link graphs
  with every optional gate enabled (the union over `if(NEXIGEN_ENABLE_COM)` blocks,
  as for every other static gate). A dependency that exists only under a gate is
  declared inside that gate, which CMake enforces itself (a link to a target that
  the current configuration does not create is a configure error), and the
  configuration with the gate off is verified by building it in CI.
- Wire the gate into `scripts/run-quality-gates.sh`, CI and CTest with a self-test,
  document it in `docs/agents/quality-gates.md`, and update
  `docs/agents/architecture-rules.md` rule 1.3 from review to enforced.

Non-goals: per-file ownership of headers by target (adapter headers such as
`logging/iceoryx2_logger.hpp` are checked against the *module's* own targets, not
their exact adapter target; see `design.md` for the stated blind spot), splitting
`CMakeLists.txt` into per-module files, changing which sources belong to a target,
and any runtime behavior.

## Capabilities

### New Capabilities

- `quality/link-graph`: the target-to-module map, the include-versus-link
  consistency rule, the link-direction rule, the unused-link report, the dated
  shrink-only baseline and the places the check runs.

### Modified Capabilities

None. `quality/module-layering` is unchanged: it governs includes; this capability
governs links and reuses its rank table.

## Impact

- **Performance / latency / memory:** none. CMake link declarations only; no source
  or generated code changes; no hot path, allocation, atomic or ns-gate is touched.
  Link line order or content can change for static libraries, which affects only
  link-time symbol resolution, verified by a green build and test run in every tree.
- **Observability:** none. No runtime event, metric or log is added; the gate reports on
  the source tree only (same decision as ADR 0015 and `slim-result-header`).
- **APIs / package:** the exported targets gain the missing edges
  (`nexigen::exec`, `sm`, `phm`, `app` → `nexigen::contracts`; `hw::can::com`,
  `synchro` → `nexigen::recorder`), a new exported `nexigen::recorder_com`, and, in
  COM builds only, `nexigen::app` → `nexigen::com` / `nexigen::phm`. A COM-enabled
  consumer of `nexigen::app` now pulls those two libraries, which the static linker
  keeps to the objects a program actually uses. Consumers that already link the full set see no change;
  consumers that linked a subset and relied on the global include root now get the
  dependency declared.
- **Code:** `CMakeLists.txt`, new `cmake/check_link_graph.py`, `cmake/link-targets.tsv`,
  `cmake/link-graph-baseline.tsv`, `tests/CMakeLists.txt`, `tests/quality/`,
  `scripts/run-quality-gates.sh`, `.github/workflows/ci.yml`.
- **Docs:** `docs/agents/quality-gates.md`, `docs/agents/architecture-rules.md`,
  `docs/adr/0017-link-graph-gate.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`,
  `docs/architecture.md` (one paragraph in the dependency rules).
