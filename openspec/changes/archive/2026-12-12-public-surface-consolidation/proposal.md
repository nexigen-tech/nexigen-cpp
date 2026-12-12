# Proposal

## Why

`install-public-surface` (ADR 0020) reached "no installed `detail/`" by **promoting 62
`detail/` headers into the public set**, not by narrowing the API. The gate that measures
the package contract (`check_detail_privacy.py`) is honest and empty, and the package is
now self-contained — but the contract it enforces grew: **617 → 721 public headers**
(+17 %) and `header_ratio` **1.627 → 1.732** (recorded in `quality/build-budget.tsv`).
Among the promoted files are headers that are internal by any reading:

`sigpipe_guard.hpp`, `time_base_seqlock.hpp`, `event_sequence_tracker.hpp`,
`variable_payload_type.hpp`, `error_mapping.hpp`, `kalman2.hpp`, `log_binding.hpp`,
`child_setup.hpp`, `path_utils.hpp`, `cpu_stat.hpp`, `throttle_tracker.hpp`,
`state_client_helpers.hpp`, `time_base_gate.hpp`, `execution_time_monitor.hpp`,
`start_report.hpp`, `rotation_scratch.hpp`, `spam_shard_state.hpp`,
`seq_lock_bank.hpp`, `registry_slot.hpp`, `waker`/`probes.hpp`, …

ADR 0020 itself lists the promoted helpers as "candidates for a later consolidation".
This change is that consolidation. Without it, "public = supported" is a label, not a
guarantee: any internal refactor still breaks consumers, which is the problem the previous
change set out to solve.

All of the promotions are still under `CHANGELOG.md` -> **Unreleased** and the repository has
no release tag, so demoting a path now breaks no released consumer. Doing this before the
next release is free; afterwards it becomes a breaking change.

## Measured classification (2026-12-12)

Every promoted header was attributed by who includes it (public header of the same module,
public header of another module, `src/`, `tools/`, `tests/`, `examples/`):

> Since this measurement, `shim-removal` retired 118 compatibility shims and
> `custom-policy-definitions` removed two more headers. The current baseline is **566
> installed public headers / `header_ratio` 1.726**. The 57-header worklist and the
> decisions below are unchanged; the ceilings are recorded against the current tree.

| Class | Count | Meaning | Decision |
|---|---:|---|---|
| Cross-module public includers | **3** | `core/fault_injection.hpp`, `core/int128.hpp`, `core/json_field.hpp` | keep public — genuinely shared vocabulary |
| Custom-policy escape hatch | **2** | `app/application_impl.hpp`, `app/application_impl_definitions.hpp` | delivered by `custom-policy-definitions` (ADR 0022); not public API |
| Own-module public includers | **57** | one or more public headers of the same module include it | classify per header with the ADR 0020 rules |

The 57 are the worklist. Each is decided by the four rules already agreed in ADR 0020
(signature by value → keep public; only inside an inline body → move the definition to a
compiled unit; member by value → opaque or keep; header-only template → keep), so the
outcome is not a matter of taste: **keep public only when the type appears in a public
signature or in a `constexpr`/default argument.**

## What Changes

- Classify all 57 own-module promotions by the ADR 0020 rules and **demote** every header
  whose type does not appear in a public signature: the header returns to
  `include/nexigen/<module>/detail/`, and each public header that needed it gets the
  matching migration (definition moved to `src/`, member made opaque, or type promoted only
  when it is genuinely in a signature).
- Record the accepted set in `cmake/public-surface.tsv`: the installed public headers that
  are not part of a signature (if any remain) with a reason and a deadline. A new entry
  fails the gate.
- Add a **shrink-only surface budget** to `quality/build-budget.tsv`: installed public
  header count and `header_ratio` are ceilings that may only fall. Target: `header_ratio`
  < 1.70 and at least 10 headers out of the public set. The original 25-header target
  assumed most promotions were cold helpers; after the hot-path/template exceptions it is
  revised to the achievable set.
- Reconcile the documentation drift found during this analysis: the main
  `openspec/specs/app/compile-surface` spec still describes the wrapper path from
  `split-application`. `custom-policy-definitions` (ADR 0022) deletes that wrapper and moves
  both definitions-support headers under `app/detail/`; after that change is archived, verify
  the main spec names `nexigen/app/detail/application_impl_definitions.hpp` and no longer
  names the deleted public wrapper.
- Record the decision and the final list in an ADR (next free number).

Non-goals: changing any type name or namespace, changing behavior, removing the
self-containment guarantee (every kept header must still compile from the installed tree),
and re-litigating the module ranks.

## Capabilities

### New Capabilities

- `quality/public-surface`: the installed public header set is a supported contract and is
  budgeted; a header may be promoted out of `detail/` only when its type appears in a public
  signature, a `constexpr` value or a default argument; every surface increase is recorded
  and dated.

### Modified Capabilities

None. `quality/detail-privacy` keeps its rule; this change adds the missing counterpart
(what may be *installed*), and `packaging` keeps its install requirement.

## Impact

- **Performance / latency / memory:** none at run time. Header moves and opaque members are
  cold-path (instrument layout, logger configuration); no hot-path signature changes, no
  allocation on a recording path.
- **Compile time:** demoting a header from the installed set does not change in-tree
  compilation; making an instrument member opaque and moving definitions to compiled units
  reduces the closure of the public metering headers (`metrics/meter.hpp` is 3.02 s today and
  is the largest remaining public API cost).
- **Observability:** none added; gate-only change plus header moves.
- **APIs / package:** the installed header count shrinks; demoted headers keep their names
  and namespaces but move back under `detail/`, so a consumer that included the promoted
  path must include the `detail/` path — which the package will not install, so the header
  effectively becomes private. Promoted paths that stay lose nothing.
- **Code:** 57 headers and their includers across `app`, `chrono`, `com`, `exec`, `hw`,
  `logging`, `metrics`, `synchro`, `tracing`; `cmake/public-surface.tsv`,
  `quality/build-budget.tsv`, `cmake/check_build_budget.py` (new metric),
  `openspec/specs/app/compile-surface/spec.md` (path fix).
- **Docs:** new ADR, `docs/agents/architecture-rules.md` (promotion rule), `CHANGELOG.md`.
