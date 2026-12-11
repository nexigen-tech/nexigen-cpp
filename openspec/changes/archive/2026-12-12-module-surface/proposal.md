# Proposal

## Why

After `layering-contracts` and `link-graph-gate` the declared link graph matches the
include graph module by module, and the gate is green with an empty baseline. That is the
best the gate can do **at module granularity**, and `docs/agents/quality-gates.md`
records the consequence as a known blind spot:

> The gate knows modules, not which target owns which header. A header in the primary
> part of M that includes another module is accepted if *any* target of M links that
> module, including a `*_com` adapter.

The tree cannot express ownership because headers are not attached to targets. Facts
from the current tree (2026-12-11):

- 26 `nexigen_*` library targets across 17 modules; **no target declares a header**.
  Sources are globbed per module (`src/<module>/*.cpp`), headers live in one flat
  `include/nexigen/<module>/`.
- Adapter headers are indistinguishable from primary ones: `logging/iceoryx2_logger.hpp`
  belongs to `nexigen_logging_com`, `metrics/iceoryx2_metric_sink.hpp` to
  `nexigen_metrics_com`, `hw/can/com/*` to `nexigen_hw_can_com` — all in the same
  directory as the primary target's headers.
- Module directories are flat: `exec` has **53 public + 16 detail** headers in one
  directory, `com` has **67 public** and is 91 % header code.
- The build system is one file: `CMakeLists.txt` 1 100 lines, `tests/CMakeLists.txt`
  1 038, `tools/CMakeLists.txt` 504. A module's target, sources, links, compile
  definitions and PCH are spread across a single 1 100-line document.
- `install(DIRECTORY include/nexigen ...)` installs by directory, so it cannot
  distinguish public from detail headers (95 detail headers are installed today, see
  `install-public-surface`).

This blocks three things at once: a truthful per-header ownership rule, the
`per-module-cmake` follow-up, and the ability to stop installing internals.

## What Changes

- Attach every header to exactly one target with **`FILE_SET HEADERS`** (CMake 3.25 is
  already required): `target_sources(<target> PUBLIC FILE_SET HEADERS BASE_DIRS include
  FILES ...)` for public headers, `PRIVATE FILE_SET` or plain sources for `detail/`
  headers that are compiled or used only internally. An unmapped header is an error.
- Upgrade the link-graph gate to **per-header ownership**: an include from a header in
  target T's public file set must be satisfied by T's own links (propagating), not by a
  sibling target of the same module. This closes the documented blind spot; the four
  daemon-config headers it currently hides become visible and are either moved to the
  adapter target or given the include they deserve.
- Split the build system **per module**: `src/<module>/CMakeLists.txt` defines that
  module's targets, sources, file sets, links, definitions and PCH; the root keeps
  options, `nexigen_options`, package config and `add_subdirectory` calls. Behavior and
  target names are unchanged.
- Subdivide the two flat modules, keeping the rank table untouched:
  - `include/nexigen/exec/{suite,instance,process,resource,control}/` and matching
    `src/exec/` directories, with forwarding shims at the old paths for one release
    (the mechanism `layering-contracts` introduced);
  - `include/nexigen/com/{pubsub,event,field,schema,video}/`, same rules.
- Switch the install rules to the file sets (`install(TARGETS ... FILE_SET HEADERS)`),
  which makes the public surface explicit and is the prerequisite for
  `install-public-surface`.
- Add the ownership rule to `docs/agents/architecture-rules.md`, a new ADR, and a
  table-driven test that every header under `include/nexigen/` is owned.

Non-goals: changing ranks, moving code between modules, changing any target's sources or
link set beyond what ownership proves wrong, and removing the shims (a later change).

## Capabilities

### New Capabilities

- `quality/target-ownership`: every header belongs to exactly one target and file set;
  the link gate checks includes against the owning target; the install surface is the
  union of public file sets; a header may be reorganized inside its module without
  changing its rank.

### Modified Capabilities

None. `quality/link-graph` keeps its rules and gains a stricter reachability input
(the owning target instead of any target of the module). Because that narrows the rule
rather than changing what is required of a module, it is expressed here as a new
capability; the final `sync` will fold the reachability wording into `quality/link-graph`
if the two read better together.

## Impact

- **Performance / latency / memory:** none. Build-system declaration only; the produced
  libraries and binaries are identical (verified by comparing the set of compiled sources
  per target and by running the full suite).
- **Compile time:** two effects with opposite signs — per-module CMake does not change
  what is compiled, while subdivision with shims adds a few forwarding headers; both are
  measured by the build-budget gate and the closure budget from `split-application`.
- **Observability:** none. No runtime event, metric or log; the gate reports on the source
  tree only (same decision as ADR 0015).
- **APIs:** target names, aliases and the installed include paths are unchanged; shims keep
  the old include paths working. New: `install()` from file sets, so the installed header
  set becomes exactly the public one (consumed by `install-public-surface`).
- **Code:** `CMakeLists.txt` split into per-module files, `cmake/check_link_graph.py`
  (ownership rule), `cmake/header-owners.tsv` if a table is kept, `tests/CMakeLists.txt`,
  `include/nexigen/{exec,com}/` reorganized with shims, `src/{exec,com}/` reorganized.
- **Docs:** ADR (next free number), `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, `docs/architecture.md` (module layout), GLOSSARY.
