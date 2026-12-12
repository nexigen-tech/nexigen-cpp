# Design

## Context

See `proposal.md` for the measurements. Constraints:

- 62 of 71 `com` headers are template-bearing (9 872 of 10 774 lines); their bodies must be
  visible to users. The transport cost (0.68 s) is inherent to any header that names an
  iceoryx2 type in a template.
- 22 headers include `nlohmann/json.hpp` (0.85 s) and 21 include `iox2/iceoryx2.hpp`
  (0.68 s); some do both. The measured cost of a header is essentially `max(json, iox2)`
  plus a small own cost.
- The project already has the pattern for decoupling: a `_json` companion header
  (`core/thread_management_json.hpp`) and `json_fwd.hpp` in `logging/dropped_stats.hpp`.
- `com` is one module and one rank; this change does not move anything between modules.
- `contracts` payloads are JSON-carrying by mandate; their out-of-line split is explicitly out
  of scope.

## Goals / Non-Goals

**Goals:**

- A vocabulary header costs ≤ 0.45 s and pulls neither heavy dependency. The
  `<format>` header alone costs 0.37 s (g++ 15.2.0) and the mandated
  `std::formatter` keeps it visible, so 0.15–0.2 s is not reachable.
- Compiled definitions for the nine plain headers and the JSON-carrying vocabulary headers:
  the JSON pairs, the free diagnostics and the plain-header operations. Other vocabulary
  bodies and the transport facade stay inline.
- A declared, checked split so the two halves cannot drift.

**Non-Goals:**

- Compiling `publisher<T>`/`subscriber<T>`/`field<T>`/`event<T>`/`server<T>`.
- Replacing iceoryx2 or changing wire formats.
- Moving `contracts` payload JSON out of line (a separate change).
- Reducing the transport closure below the iceoryx2 floor.

## Decisions

### D1. Two groups, declared in one file

`cmake/com-groups.tsv`:

```
# header	group
com/pubsub/error.hpp	vocabulary
com/event/event_id.hpp	vocabulary
com/pubsub/publisher.hpp	transport
...
```

The gate reads it, applies the vocabulary rule (no `iox2`, no `nlohmann/json.hpp`) and requires
every header under `include/nexigen/com/` to have a row. `detail/` headers are transport by
default and listed too, so a new header cannot appear unclassified.

*Alternative:* infer the group from `template` presence. Rejected: `error_mapping` is plain and
`event_id` is plain, but `event_options` is a template over a vocabulary shape; a declared list
is small and unambiguous.

### D2. Vocabulary serialization moves out of line

For a vocabulary type with `to_json`/`from_json`, the header declares them and includes
`<nlohmann/json_fwd.hpp>`; `src/com/<area>/<name>.cpp` defines them, together with the free
`to_string` diagnostics and the other non-template bodies. The `std::formatter`
specializations, the `constexpr` enum helpers (`to_string`/`from_string`, the `EnumTraits`
tables) and trivial accessors stay header-inline: they must be visible for formatting or
constant evaluation and need `<format>`, not the parser. Removing the parser removes the
`max(json, format)` term; the residual is the `<format>` floor (0.37 s alone), so the achieved
vocabulary cost is 0.35–0.43 s.

This is the same mechanism the JSON-free effort applied to `core`, now applied to the types
that are non-template and therefore *can* be compiled.

*Alternative:* keep them inline and accept 0.85 s. Rejected: 42 files pay it for an enum.

### D3. `event_id` stops constructing the transport value

The shape check found that the transport type was a stored member only to serve `handle()`,
and `handle()` had a single consumer in `event.hpp`. The header now stores the numeric tag;
the transport value is built at the notification call in `event.hpp`, and
`src/com/event/event_id.cpp` holds the compiled `to_string`. The vocabulary header keeps
neither the transport type nor the include. The residual is the mandated `std::formatter` and
its `<format>` floor, not the transport.

### D4. Compiled units are per area

The existing `src/com/CMakeLists.txt` keeps its module-wide `file(GLOB_RECURSE ...)` source
list (the project's source pattern; the header file sets stay explicit). The vocabulary
definitions live under `src/com/<area>/<name>.cpp`, one file per header, matching the
file-per-entity rule.

### D5. Transport closure is a recorded ceiling, not a target

`cmake/header-closure-budget.tsv` gains the largest transport headers with their current
closures. The point is not to shrink them (the transport is 0.68 s regardless) but to make a
new dependency visible when it appears in a template.

### D6. Documentation states the rule, not the numbers

`docs/agents/architecture-rules.md` gets: a vocabulary type in `com` may not include the
transport or the JSON parser; a transport template may, and its closure is budgeted. The ADR
holds the measurements and the rationale.

## Risks / Trade-offs

- **[Out-of-line `to_json` requires linking `nexigen::com`]** → every consumer that
  serializes a vocabulary type links it; the packaging consumer test proves it. The
  COM-optional telemetry configs keep the run-scoped service-name helpers inline precisely so
  they do not acquire that link (recorded in the spec and ADR 0025).
- **[`event_id` cannot be decoupled if the transport type is a member]** → resolved: the type
  was a member only to serve `handle()`, whose single consumer is `event.hpp`; the header
  stores the numeric tag and `event.hpp` builds the transport value.
- **[Moving definitions out of line can change inlining of small JSON writers]** → JSON is cold
  path by mandate; the allocation trap and latency gates do not touch it.
- **[The group list is another file to maintain]** → it is one row per header and the gate
  fails on a missing row; `module-surface` already established this pattern for ownership.
- **[A template header cannot be compiled and stays expensive]** → accepted and measured; the
  alternative is a redesign of the transport wrapper, out of scope.

## Migration Plan

1. Land `cmake/com-groups.tsv` with the current classification and the check; green with today's
   tree (the vocabulary rule will initially fail for the 22 JSON headers — see step 2, so the
   gate lands with a dated baseline and the baseline disappears as the migrations land).
2. Migrate the vocabulary headers in batches: ids/outcomes, then error/status family, then
   timestamps and transport header; delete baseline rows per batch.
3. Compile the 9 plain headers.
4. Add the transport closure ceilings; re-measure; write the ADR; update docs.
5. Rollback: each batch is a separate commit; the baseline row returns with the header.

## Open Questions

- Whether `event_id` can drop the transport include — resolved: it can, because the transport
  value was only needed by `handle()`; `event.hpp` converts from the stored tag.
- Whether `contracts` should follow the same out-of-line pattern. Deferred; it has its own
  mandate carve-out.
