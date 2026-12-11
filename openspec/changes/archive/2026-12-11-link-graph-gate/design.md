# Design

## Context

See `proposal.md` for the measured mismatches. Constraints that shape the approach:

- All modules share `include/nexigen/<module>/`. Include-path visibility is global, so
  the compiler never reports a missing link for a header include; only the final link
  and the exported package expose it. The include graph is therefore the ground truth
  and the link graph must be made to agree with it (architecture rule 1.3).
- `CMakeLists.txt` is a single 1 057-line file. Module sources are globbed per
  directory (`src/<module>/*.cpp`), headers are not attached to targets, and COM-gated
  targets (`com`, `phm`, `sm`, `synchro`, `state_client`, `exec_control`, the `*_com`
  adapters) sit inside `if(NEXIGEN_ENABLE_COM)`.
- Some modules own several targets: `hw` has `nexigen_hw_can` and `nexigen_hw_can_com`;
  `exec` has `exec`, `state_client`, `exec_control`; `logging`/`metrics`/`tracing` each
  have a header-only `*_com` adapter; `canopen` has `canopen_observability`. Header files
  of these adapters live in the same `include/nexigen/<module>/` directory as the
  primary target's headers (for example `logging/iceoryx2_logger.hpp` next to
  `logging/log_frame.hpp`), so a header cannot be attributed to a target by directory.
- The rank table `cmake/layering.tsv` already exists and the baseline machinery of
  `check_layering.py` is the model: dated, shrink-only, expired rows fail.
- `Application<Policy>` (`app/application.hpp`) is a template whose COM use is selected by
  the policy; `nexigen_app` is built and used without COM for settings, which is why
  `app` includes `com` headers yet cannot honestly link `com` today.

## Goals / Non-Goals

**Goals:**

- Every cross-module include is backed by a declared link of the right visibility.
- No declared link points up or sideways in rank.
- The recorded debt is small, dated and only shrinks.
- The mapping from CMake targets to modules is data, reviewed, and complete.

**Non-Goals:**

- Per-file attribution of headers to targets (blind spot, D3).
- Splitting `CMakeLists.txt` per module (`per-module-cmake`); this change makes that
  split mechanical by making the declared graph true first.
- Checking `tools/`, `tests/`, `examples/` links; their targets link what they need and
  are validated by building.
- Detecting transitive over-linking beyond direct unused links (D5).

## Decisions

### D1. A static parser, not a configured build tree

The gate parses `target_link_libraries(<target> [PUBLIC|PRIVATE|INTERFACE] ...)`
calls with a regex over `CMakeLists.txt`, keeping only `nexigen_*` tokens and recording
the visibility keyword in force. Branches of `if()` are merged (a union), variables and
generator expressions are ignored, and the parser fails loudly if a `nexigen_` token is
found inside `${...}` or `$<...>`. This matches every other static gate (no build tree
needed in hooks and CI).
*Alternative:* `cmake --graphviz` or the CMake File API on a configured tree. Exact and
including conditionals, but needs a configured tree and a COM-ON and COM-OFF run, which
the pre-commit hook does not have. Kept as a possible CI-only cross-check.
*Trade-off:* the union over-approximates links under `if(NEXIGEN_ENABLE_COM)`, so the
gate can miss a link that exists only in one configuration. CI builds both configurations,
so a real missing link still fails there.

### D2. Target table is data

`cmake/link-targets.tsv` (`target<TAB>module<TAB>role`, role `primary` or `secondary`)
maps every `nexigen_*` library target. Today's rows: primary targets
`nexigen_core`, `chrono`, `com`, `contracts`, `diagnostics`, `logging`, `metrics`,
`tracing`, `recorder`, `phm`, `sm`, `app`, `synchro`, `exec`, `hub`, `canopen`,
`nexigen_hw_can` (primary for `hw`); secondary targets `hw_can_com`, `state_client`,
`exec_control`, `canopen_observability`, `logging_com`, `metrics_com`, `tracing_com`,
`recorder_com` (new). `nexigen_options` is an infrastructure target and is listed as
`ignore`. Naming derivation was rejected: `hw_can` and `state_client` do not start with
their module name, and a new module should have to touch a reviewed table.

### D3. Reachability: all of a module's own targets, then primary targets only

For module M, the set of linked modules starts from the links of **every** target of M
(its secondaries included) and continues only through the **primary** target of each other
module L. Consequences:

- `logging/iceoryx2_logger.hpp` including `com` is satisfied by `nexigen_logging_com`,
  which links `nexigen_com`, because it is a target of `logging` itself.
- `app` including `com` is **not** satisfied through `app → logging → logging_com →
  com`, because the walk passes through `logging`'s primary target only. That is the
  intended finding: `app` cannot reach `com` on its own.
- Visibility: headers need a path of `PUBLIC`/`INTERFACE` edges; sources accept any edge.

*Blind spot, stated:* a header in the primary part of M that includes `com` is
satisfied if some secondary target of M links `com`; the gate does not know which target
owns which header. Per-file ownership needs the per-module CMake split (or a
glob → target table, rejected here as a second source of truth that would rot). The
residual cases are the daemon-config headers in `logging`, `metrics`, `tracing` that
include `com`; they are listed in the ADR as the first candidates for the per-module split.

### D4. Rank rule on links reuses the layering table

For every declared edge `A → B` between mapped targets of different modules,
`rank(B) < rank(A)` must hold. Third-party links (`Threads::Threads`, `iceoryx2-cxx::...`)
are not `nexigen_*` tokens and are ignored.

### D5. Unused-link report is direct and module-level only

A direct link from a target of M to a target of N is "unused" when no file of M includes
a header of N. Transitive necessity (M needs N's symbols through a header-only chain via
L) is deliberately not modelled: the gate would need a symbol-level analysis. The four
current cases (`canopen` → `chrono`, `hw_can_com` → `logging`/`metrics`/`tracing`) are
removed after a clean build in all trees proves them redundant; if a build shows one is
needed, it is kept and baselined with a reason instead of removed.

### D6. Baseline format and ceilings

`cmake/link-graph-baseline.tsv`:
`module<TAB>dependency<TAB>rule<TAB>kind<TAB>count<TAB>deadline<TAB>reason`, where rule is
`include-without-link`, `link-against-rank` or `link-without-include`, kind is `hdr`,
`src` or `-`, and count is the include-line ceiling. A count above the row fails; a count
below the row fails as stale (so the row is lowered, like `core-detail-count`), and an
expired deadline fails. Parsing and date logic are imported from `check_layering.py` to keep
the two gates identical in behavior. Deadline `2027-03-31`.

### D7. What is repaired

Every mismatch is repaired by declaration in this change; the baseline ends empty.
Declaration edits only, no code moves:

| Edit | Closes |
|---|---|
| `nexigen_contracts` linked `PUBLIC` by `exec`, `sm`, `phm`, `app` | 61 lines (`hub` gets it through `exec`) |
| `nexigen_recorder` linked by `hw_can_com` and `synchro` | 3 lines |
| `nexigen_logging`, `nexigen_tracing` linked `PRIVATE` by `nexigen_recorder` | 2 lines |
| new `nexigen_recorder_com` (INTERFACE, COM gate) = recorder + com | 10 lines, `video_drain.hpp` |
| remove `canopen` → `chrono`, `hw_can_com` → `logging`/`metrics`/`tracing` | 4 unused links |
| `nexigen_com` and `nexigen_phm` linked `PUBLIC` by `nexigen_app` **inside `if(NEXIGEN_ENABLE_COM)`** | 15 lines (`application.hpp`, `policies/iceoryx2_policy.hpp`) |

`nexigen_contracts` links `com` only when COM is enabled, so linking contracts from
`exec` and `app` is configuration-neutral.

**Why `app` is not deferred.** An earlier draft kept `app` → `com`/`phm` in the baseline
on the grounds that `Application<Policy>` is a COM-optional template. That reasoning
does not survive the configuration model in D8: in every configuration where
`Application` can be used at all, COM is on and `phm` exists, so the dependency is real
there and belongs on the target inside the gate. Deferring it produced a row that the
gate cannot see (see D8) and that no build configuration needs to keep. The
`Application` slimming stays worthwhile as structure and compile-time work, but it is no
longer a gate unblocker; `TODO.md` records it that way.

**Ownership caveat for the recorder adapter.** `nexigen_recorder_com` counts as a
`recorder` target, so per D3 its `com` link satisfies the `video_drain.hpp` include for
the gate even if the header stayed attached to the primary target. The gate therefore
cannot prove that `video_drain.hpp` belongs to the adapter; the repair is real only
because the consumers (`tools/nexigen-recd`, the video-drain tests) are repointed at
`nexigen_recorder_com`. That repoint is the verification, not the gate.

*Note on rank:* `recorder` (3) linking `logging` and `tracing` (2) is downward and legal.
`hw_can_com` (hw, 5) and `synchro` (4) linking `recorder` (3), `app` (4) linking `com` (1)
and `phm` (3) are downward and legal.

### D8. The gate models the all-options-enabled configuration

The parser unions `if()` branches, so the gate sees every optional edge as present. This
is a deliberate model, not an accident, and it changes what the gate can conclude:

- An include satisfied only through a COM-gated edge is treated as satisfied. `app` → `com`
  is satisfied by `app → contracts → com` as soon as `app` links contracts, because
  `nexigen_contracts` links com inside the COM gate. That is why task 4.1 already removes
  the `app` → `com` violation, and why the row must not be re-added.
- The model is honest as long as a dependency that exists only under a gate is declared
  inside that gate: with the gate off, the target does not exist and CMake itself fails
  the configure (`target_link_libraries: Target nexigen_phm not found`). No gate support is
  needed for that; the non-COM configure is the check.
- The gate cannot distinguish "declared only in COM builds" from "always declared", and it
  cannot prove that the non-COM build links. Those two properties are verified by building
  the non-COM tree in every task group and in CI, not by the gate.

*Alternative:* make the gate configuration-aware (`--with-com on|off` and a per-edge
condition tag). Rejected for this change: it doubles the table and the baseline, and the
only known conditional edges are the COM ones that CMake already guards. It stays an
option for the per-module split, where each target's configuration is explicit.

## Risks / Trade-offs

- **[Regex parser misreads CMake]** → The parser has a fixture suite built from the real
  file shapes (multi-line calls, mixed `PUBLIC`/`PRIVATE` in one call, comments) and fails
  loudly on constructs it cannot read (variables, generator expressions around
  `nexigen_*` tokens) instead of skipping them.
- **[Adding links changes static-link order or pulls a COM dependency into a non-COM
  build]** → `contracts` links `com` only under the COM gate; every tree (COM on and off)
  is built and tested, and the package smoke test links the installed targets.
- **[Over-approximation of conditionals]** → documented in D1; CI builds both
  configurations.
- **[Blind spot for adapter headers]** → documented in D3 and listed in the ADR as input
  for `per-module-cmake`.
- **[Removing an "unused" link breaks a final link]** → D5: remove only after a green
  build in all trees; otherwise baseline with a reason.
- **[Exported package gains edges]** → intended; consumers get the dependency they already
  needed. Listed in the release notes and the ADR.

## Migration Plan

1. Land the gate, target table and a baseline that captures all 12 pairs / 91 lines, so
   the gate is green from its first commit and every later edit can only shrink it.
2. Repair declarations in the order of D7, deleting or lowering the matching baseline rows
   in the same commit; build all trees after each.
3. Update the docs and write ADR 0017.
4. Rollback: each declaration edit is a separate commit; reverting one restores its
   baseline row in the same revert.

## Open Questions

- Whether to add the File-API cross-check as a CI-only job once the per-module split lands.
  It does not change specs or tasks now.
- Whether `hub` should link `contracts` directly instead of through `exec`. The gate
  accepts both; decided when `hub` is next touched.
