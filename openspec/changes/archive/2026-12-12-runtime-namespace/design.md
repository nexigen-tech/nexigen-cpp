# Design

## Context

See `proposal.md` for the measured blast radius. Facts that shape the approach:

- The module `runtime` (rank 1) exists and owns the ten headers; only the namespace lags.
  ADR 0024 records the deferral.
- There is no release (`git tag` empty, `CHANGELOG.md` → Unreleased), so the project's own
  precedent is to move paths instead of aliasing them (`shim-removal`, ADR 0021).
- The serialization mandate machinery is `nexigen::core::mandate`, the settings helpers are
  `nexigen::core::settings_io`, and `EnumTraits` is a `core` template. The runtime types use
  all three, so the runtime module still depends on `core` — that is the intended rank edge.
- `WorkerThread` has a `std::formatter` specialisation (`worker_thread_format.hpp`) and a JSON
  pair (`worker_thread_json.hpp`); ADL must find the JSON pair in the type's own namespace, so
  it moves with the type.
- `check_naming.py` already scans declarations; a namespace check can reuse its parsing.

## Goals / Non-Goals

**Goals:**

- Every declaration under `include/nexigen/runtime/` names `nexigen::runtime` (or a
  sub-namespace).
- No call site keeps the old spelling; no alias keeps both spellings alive.
- A gate so the next module cannot drift.

**Non-Goals:**

- Renaming any type, member or header file.
- Changing the module ranks, the target names, or the include paths.
- Renaming other namespaces (`nexigen::core::mandate`, `nexigen::core::settings_io`, the
  `core` vocabulary) — they are correctly named.
- Providing a compatibility alias for the old spelling.

## Decisions

### D1. `nexigen::runtime` and its sub-namespaces

`nexigen::core::affinity` becomes `nexigen::runtime::affinity`; the internal
`thread_management_detail` becomes `nexigen::runtime::thread_management_detail`. The latter is
a detail namespace and keeps its name to avoid churn inside the header.

### D2. Vocabulary stays in `core`, including the enum specialisations

`EnumTraits<runtime::SchedulingPolicy>` and `EnumTraits<runtime::ThreadApplyMode>` remain in
`namespace nexigen::core`, because they specialise the `core::EnumTraits` template; C++ allows
the specialisation only in the template's namespace (or the type's enclosing namespace when
the type is a member). `core::mandate`, `core::settings_io`, `core::SettingsDiagnostic`,
`ErrorCode`, `Result`, `Status` are untouched. The runtime module therefore keeps its
`runtime → core` edge, which the rank table already requires.

*Alternative:* move `EnumTraits` into the type's namespace via a trait rebinding. Rejected: it
changes a stable vocabulary mechanism for a cosmetic gain.

### D3. JSON and format travel with the type

`to_json`/`from_json` for `CpuSet`, `ThreadSpec`, `SchedulingPolicy`, `ThreadApplyMode`,
`ThreadApplyReport` and `WorkerThread<Body>` move to `nexigen::runtime`, because ADL resolves
them in the type's associated namespace. The `std::formatter` specialisation is declared in
`namespace std` and updated to `nexigen::runtime::WorkerThread<Body>`. The free
`nexigen::to_string` generic still resolves: `nexigen::runtime` is nested in `nexigen`, so
ordinary lookup from a runtime translation unit finds it, exactly as the mandate header
documents for other modules.

### D4. No alias, no shim

The old spelling is removed outright. A `namespace nexigen::core { using runtime::ThreadSpec; }`
alias would preserve the mismatch the change exists to remove, and the namespace gate would
have to exempt it. With no release, the cost is zero for external consumers.

### D5. Migration order

Declarations first (`include/nexigen/runtime/`, `src/runtime/`), then call sites in dependency
order: `chrono`, `logging`, `metrics`, `tracing`, `phm`, `sm`, `synchro`, `app`, `exec`, `hw`,
`hub`, `canopen`, `recorder`, `com`, `contracts`, `diagnostics`, then `tools`, `tests`,
`examples`, `benchmarks`. The edits follow that order for review, but the rename is **atomic**
because D4 forbids a compatibility alias: a declarations-only commit cannot compile while any
call site still spells the old namespace. The compiling state, and therefore the rollback
unit, is the whole rename; the gates run on that state.

### D6. The namespace gate

`cmake/check_module_namespace.py` scans `include/nexigen/<module>/**/*.hpp`, extracts
every top-level `namespace` block, and fails when one is not `nexigen::<module>` or a
sub-namespace of it. A `std` block is allowed for the formatter specialisations, and a
`nexigen::core` block only when it holds nothing but `EnumTraits` specialisations.
Exceptions (for example a header that legitimately forward-declares a sibling module's
type) are listed with a reason.

*Alternative:* put the rule in `check_naming.py`. Rejected: naming is about identifiers;
namespace ownership is a layering concern and belongs beside the other module checks.

### D7. Verification is behavioral, not structural

The change must produce identical binaries in behavior: the full suite, the allocation traps,
the latency gates, the packaging test and a ±5 % compile-cost comparison on
`runtime/thread_management.hpp` and `runtime/worker_thread.hpp`. If a cost moves, an include
slipped.

## Risks / Trade-offs

- **[A call site is missed]** → the build fails immediately (unknown namespace); the module
  commits are small and each one compiles.
- **[A test hides an unqualified name]** → unqualified uses inside `namespace nexigen::core`
  blocks are converted to `nexigen::runtime` blocks, not to `using` declarations, so the
  compiler proves the move.
- **[ADL breaks for JSON pairs]** → the pairs move with the types; the JSON round-trip tests
  are the oracle.
- **[Formatter specialisation lost]** → `worker_thread_format.hpp` is updated in the same
  commit and the formatting test covers it.
- **[Namespace gate finds unrelated mismatches]** → the first run lists them; a short
  exceptions file with reasons is added rather than weakening the rule.

## Migration Plan

1. Record the baseline (symbol counts, file counts, compile-cost samples) and add the
   namespace gate with an exceptions file seeded from the current tree.
2. Rename the declarations and `src/runtime/`; build.
3. Migrate call sites module by module; each commit green.
4. Verify: full suite, gates, packaging, cost comparison.
5. Write ADR 0026, update docs and changelog.
6. Rollback: one revert of the atomic rename. D4 rules out an alias, so there is no
   intermediate compiling state in which a module's call sites are reverted separately.

## Open Questions

- Whether the namespace gate should be extended to `src/` as well (a source file may declare a
  local helper namespace). Leaning no; `include/` is the public surface and the evidence that
  matters.
