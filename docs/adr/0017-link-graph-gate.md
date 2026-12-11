# ADR 0017 — Link-graph gate and the all-options-on model

- **Status:** Accepted
- **Date:** 2026-12-11
- **Scope:** `CMakeLists.txt`, `tools/CMakeLists.txt`, `tests/CMakeLists.txt`,
  `cmake/link-targets.tsv`, `cmake/link-graph-baseline.tsv`,
  `cmake/check_link_graph.py`
- **Change:** `openspec/changes/link-graph-gate`

## Context

ADR 0015 gated the include graph: a file may include only its own module and
strictly lower ranks. Nothing read the CMake link graph, and the two had
drifted. Every module shares the `include/` root, so a header that names
another module's header compiles whether or not its target links that module;
the mismatch appears only when an installed consumer links the exported
package or when a final link step needs a symbol.

A read-only scan of the tree before this change found 12 module pairs and 91
include lines without a declared link (five of them `contracts`, which had just
been created and was linked by no one), plus four declared links with no
include evidence. The rank table was also unverified on the link side: the
include gate cannot prove that no target links upward.

## Decision

### The include graph is the truth; the link graph must agree

`cmake/check_link_graph.py` parses `target_link_libraries` calls, maps every
`nexigen_*` library target to a module through `cmake/link-targets.tsv`
(`primary`, `secondary` or `ignore` for infrastructure), and checks four
things:

- **include without link** — every module a file of M includes is reachable
  from M's targets. A public-header include needs a propagating
  (`PUBLIC`/`INTERFACE`) edge; a source include accepts any edge.
- **link against rank** — a declared edge between two modules points strictly
  downward in `cmake/layering.tsv`; third-party links are not `nexigen_*` and
  are ignored.
- **link without include** — a direct module-to-module link that no include of
  the linking module justifies is reported.
- **unmapped/stale target** — every `add_library(nexigen_*)` target has exactly
  one row, and no row names a target CMake no longer declares.

### A static parser, not a configured build tree

The parser reads `target_link_libraries` text: multi-line calls, comments,
`PUBLIC`/`PRIVATE`/`INTERFACE` tracking and the union of `if()` branches. It
needs no configured tree, so the pre-commit hook, `scripts/validate.sh`, CI and
CTest run the same check. It fails loudly when a `nexigen_` target appears
inside a variable or generator expression it cannot read; the only exception is
the build-tree infrastructure target `nexigen_options`.

The alternative — the CMake File API or `cmake --graphviz` on a configured
tree — is exact and sees conditions, but the pre-commit hook has no configured
tree, and it would need a COM-ON and a COM-OFF run. It remains a possible
CI-only cross-check after the per-module split.

### Reachability: all of a module's targets, then primary targets only

Reachability for module M starts from every target of M (its `*_com` adapters
and `state_client`/`exec_control` secondaries included) and continues only
through the **primary** target of another module. Consequences:

- a header of M that includes `com` is satisfied by M's own COM adapter, which
  is a target of M;
- M cannot reach `com` through another module's adapter, because the walk
  passes through that module's primary target only.

*Blind spot, stated:* the gate knows modules, not which target owns which
header. A header in the primary part of M is accepted if any target of M links
the dependency, including an adapter. Per-file ownership needs the per-module
CMake split (a glob-to-target table would be a second source of truth that
rots). The residual cases are the daemon-config headers in `logging`, `metrics`
and `tracing` that include `com`; they are first candidates for that split.

### The gate models the all-options-enabled configuration

The parser unions `if()` branches, so the gate treats a link declared inside
`if(NEXIGEN_ENABLE_COM)` as present. This is deliberate: it matches how every
other static gate reads the tree and keeps one table for both configurations.
It is honest only if a dependency that exists solely under an option is also
declared inside that option's block; CMake then enforces the other
configuration itself — linking `nexigen_phm` outside the gate fails a
`NEXIGEN_ENABLE_COM=OFF` configure with a missing target, and the non-COM tree
build is the real verification for non-COM behavior.

That model is why **no rows are deferred**. An earlier draft kept `app` → `com`
and `app` → `phm` in the baseline on the grounds that `Application<Policy>` is
a COM-optional template. The reasoning did not survive the model: `app` →
`com` is satisfied as soon as `app` links `contracts`, because
`nexigen_contracts` links `com` inside the COM gate; and `app` → `phm` is a
real dependency in every configuration where `Application<Policy>` and
`SupervisedEntity` are usable. Both are declared inside the COM gate instead of
baselined. The `Application` slimming remains worthwhile as structure and
compile-time work, but it is no longer a gate unblocker.

### Adapter ownership caveat

`nexigen_recorder_com` is an `INTERFACE` adapter that links `nexigen_recorder`
and `nexigen_com`; `video_drain.hpp` needs the transport, so the adapter
carries it and the primary `nexigen_recorder` stays COM-free. Because the
adapter is a `recorder` target, per the reachability rule it also satisfies the
include for the gate. The gate therefore cannot prove that `video_drain.hpp`
belongs to the adapter; the repair is real because the only two consumers
(`tools/nexigen-recd` and the video-drain tests) are repointed at it. That
repoint is the verification, not the gate.

### Exported-package effect

The change adds real graph edges: `nexigen::contracts` from `exec`, `sm`,
`phm`, `app`; `nexigen::recorder` from `nexigen_hw_can_com` and `synchro`;
`nexigen_logging`/`nexigen_tracing` privately from `nexigen_recorder`; a new
exported `nexigen::recorder_com`; and, only in COM builds, `nexigen::app` →
`nexigen::com` / `nexigen::phm`. A COM-enabled consumer of `nexigen::app` now
pulls those two libraries, which the static linker keeps to the objects the
program uses. Consumers that already linked the full set see no change;
consumers that linked a subset and relied on the global include root now get
the dependency declared.

### Relation to `per-module-cmake`

This change makes the declared graph true and checked without splitting
`CMakeLists.txt`. `per-module-cmake` can now move declarations into
`src/<module>/CMakeLists.txt` mechanically, and the adapter blind spot above is
one of its inputs: per-file target ownership is what lets the gate distinguish
an adapter header from a primary-header include.

## Consequences

- The gate is green with an empty `cmake/link-graph-baseline.tsv`. The file
  stays as the mechanism for future dated debt; re-adding any row fails the
  check.
- `docs/agents/architecture-rules.md` rule 1.3 is **[now]**, and
  `docs/agents/quality-gates.md` documents the target table, the baseline
  semantics and the blind spot.
- No runtime behavior, allocation, atomic, latency or observability path
  changes: this is CMake declarations plus static analysis.
- Follow-ups in `TODO.md`: `per-module-cmake` builds on a true declared graph,
  and the `application` slimming is recorded as structure/compile-time work.
