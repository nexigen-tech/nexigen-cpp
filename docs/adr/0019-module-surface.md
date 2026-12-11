# ADR 0019 — Header ownership, per-module build files and module subdivisions

- **Status:** Accepted
- **Date:** 2026-12-11
- **Scope:** `include/nexigen/`, `src/`, `CMakeLists.txt`,
  `src/<module>/CMakeLists.txt`, `cmake/check_link_graph.py`,
  `cmake/check_configure_baseline.py`, `cmake/ConfigureBaseline.cmake`
- **Change:** `openspec/changes/module-surface`

## Context

The link-graph gate introduced by ADR 0017 proved that the declared module link
graph matches the include graph, but only at module granularity: an include in
one of a module's headers was accepted when *any* target of that module linked
the dependency, including a `*_com` adapter. `docs/agents/quality-gates.md`
recorded the consequence as a known blind spot. The tree could not do better
because headers were not attached to targets: 26 targets, 617 headers, no
declaration connecting the two.

The same missing connection blocked the install change: `install(DIRECTORY
include/nexigen ...)` installs internals and cannot tell a primary header from
an adapter header. The build system was also one 1 100-line file, and `exec`
(53 public + 16 detail headers) and `com` (67 public headers) were flat.

## Decision

### Ownership is a CMake fact

Every header under `include/nexigen/` is listed by exactly one target in a
`FILE_SET HEADERS` (`cmake/header-ownership.cmake` was the transitional step;
the lists now live beside the target). `detail/` headers are a `PRIVATE` file
set, or plain internal sources on an `INTERFACE` target, which CMake cannot put
in a private file set. The ownership pass in `cmake/check_link_graph.py` parses
those `FILES` lists, rejects an unowned header, a header claimed by two targets,
a header owned by a different module, and any `${...}`/`$<...>` entry (a header
must be named literally). The map is available as JSON with `--json`.

Ownership is deliberately not a separate `cmake/header-owners.tsv`: a table
beside the target drifts from the target. The gate's parsed map is a cache, not
a source of truth.

### The link gate resolves includes against the owning target

An include in a header owned by target `T` must be satisfied by a link of `T`
itself; a `PUBLIC`/`INTERFACE` file set requires a propagating link, an
internal header accepts any visibility. A sibling target of the same module no
longer satisfies the include. Includes from `src/`, `tools/`, `tests/` and
`examples/` keep module granularity, because those files have no ownership row.
The gate is `cmake/check_link_graph.py`; its self-test covers the three new
scenarios (sibling adapter rejected, adapter header satisfied by its own links,
source include still module-scoped).

The first run found three daemon-config headers owned by the primary target but
including `com`: `logging/log_daemon_config.hpp`,
`metrics/metric_daemon_config.hpp` and `tracing/trace_daemon_config.hpp`
(`recorder/recorder_daemon_config.hpp` does not include `com`). Each was
resolved by the first option in design D3: move it to the module's `*_com` file
set. The tree needs no link-graph baseline row; the baseline stays empty.

### One module, one build file

`src/<module>/CMakeLists.txt` defines the module's target, sources, file sets,
include directories, definitions, links and PCH. The root file keeps options,
`nexigen_options`, dependency discovery, the PCH function, `add_subdirectory`
calls in rank order, package export/install, and the coverage/fuzzer/quarantine
includes. COM-gated targets live in their module's `com/`, `state_client/` or
`control/` subdirectory and are added inside one `if(NEXIGEN_ENABLE_COM)`
block. The root fell from 1 127 to 387 lines.

The split is checked by a configure-equivalence fixture
(`tests/quality/fixtures/configure-baseline-{nocom,com}.tsv`, written by
`cmake/ConfigureBaseline.cmake`, compared by
`cmake/check_configure_baseline.py`): every library target's sources, include
directories, definitions, options, links and PCH are identical before and after
the split in both COM configurations. Every configure writes
`configure-current.tsv`, and the CTest entry `nexigen_configure_equivalence`
compares it with the fixture. `nexigen_install_surface_test` installs a COM
build into a scratch prefix and asserts the header tree equals the public
ownership map.

### Subdivisions stay inside the rank

`include/nexigen/exec/` is grouped into `suite/`, `instance/`, `process/`,
`resource/`, `control/` and `state/`; `src/exec/` mirrors those directories.
`include/nexigen/com/` is grouped into `pubsub/`, `event/`, `field/`, `schema/`
and `video/` (with `e2e/`, `concepts/` and `detail/` unchanged); `src/com/`
mirrors `pubsub/` and `event/`. `cmake/layering.tsv` is untouched: rank and
module name do not change.

Each moved public header leaves a marked forwarding shim
(`// nexigen-shim: forwards to <new path>`) at its old path. The shims are
installed through the owning target's public file set for one release. The
repository uses only the new paths; the layering gate still permits a shim only
in the compatibility and packaging-consumer tests.

### Install comes from the file sets

`install(TARGETS ... FILE_SET HEADERS)` replaces `install(DIRECTORY ...)`. The
installed header tree is the union of the exported targets' public file sets;
private file sets are not installed. The COM adapters (`logging_com`,
`metrics_com`, `tracing_com`, `state_client`, `exec_control`) joined the export
set so their public headers are not lost. The custom-policy compile unit
(`src/app/application.cpp`) remains a deliberate installed implementation file
until `install-public-surface` promotes the public/detail split.

**Transitional packaging state (accepted regression).** No header from a
private file set is installed. The 54 public headers that still include their
own `detail/` headers therefore cannot compile from the installed tree, so
`tests/packaging/smoke_test.sh` stays red until `install-public-surface`
migrates those headers. That regression is accepted and recorded in the change
task and spec: a package that leaks internals would make the migration harder
to see. The follow-up change owns the fix; `module-surface` does not add a
`PATTERN` exception or reinstall detail through a side rule.

**Coverage measurement.** The `app` and total floors are measured on a coverage
tree configured with `NEXIGEN_BUILD_EXAMPLES=OFF`. Example-only headers (for
example `app/detail/embedded_time_base.hpp`) are compiled by examples that the
coverage run does not execute, so leaving examples on adds uncovered lines to
the denominator rather than measuring the tested source set. `scripts/validate.sh`
and the CI coverage job pin the same configuration; no ratchet floor is lowered.

## Consequences

- The blind spot closes: ownership is checked, and a primary header cannot
  borrow a sibling adapter's link.
- `install-public-surface` can consume the JSON ownership map (`--json`) to
  migrate the 54 public headers that still include their own `detail/`.
- The build system is navigable per module; the equivalence fixture makes a
  future move visible.
- Shims are a bounded debt: remove them after the documented release window,
  delete their file-set entries, and delete the compatibility-test includes.
  Follow-up: `tests/CMakeLists.txt` is still one file and splits separately.
