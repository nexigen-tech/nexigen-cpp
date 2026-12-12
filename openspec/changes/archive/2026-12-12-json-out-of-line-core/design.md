# Design

## Context

See `proposal.md` for the prototype numbers. Constraints:

- `core/enum_engine.hpp` already exists (the JSON-free enum name engine from
  `slim-result-header`); `core/enum_traits.hpp` is the engine plus the JSON glue
  (`enum_to_json`, `enum_from_json`, `read_enum`, `read_optional_enum`).
- `EnumTraits<ErrorCode>` and `EnumTraits<LogLevel>` specialisations live in the vocabulary
  headers and use the engine only; they do not need the parser.
- A non-template inline `to_json` in a header requires a complete `nlohmann::json`; the only way
  to remove the include is to declare and define it elsewhere. A template `to_json` (for
  `WorkerThread<Body>` and friends) cannot be compiled and stays inline — out of scope here.
- Every consumer already links `nexigen::core`, so a compiled definition needs no consumer
  change. This was the deciding argument against companion headers.
- `nexigen_core` is currently an INTERFACE target; `src/core/CMakeLists.txt` exists (from
  `module-surface`) but declares no sources.

## Goals / Non-Goals

**Goals:**

- The two most-included vocabulary headers become JSON-free and halve their include cost.
- No consumer migration, no new public headers, no behaviour change.
- The metric ceiling follows the measured result, and the 40 % ambition becomes a planned
  program rather than an unmet date.

**Non-Goals:**

- Converting the other 227 JSON carriers (a module-wide program, planned separately).
- Splitting `enum_traits` (measured: zero headers include it without already including the
  parser, so the split buys nothing on its own).
- Making `nexigen_core` configurable, moved between ranks, or merged with `runtime`.
- Changing any JSON output, type or namespace.

## Decisions

### D1. Compiled definitions in a static `nexigen_core`

`nexigen_core` becomes `add_library(nexigen_core STATIC src/core/*.cpp)` with the same usage
requirements, the same export name and the PCH. Two units:

```cpp
// src/core/error_code_json.cpp
#include <nexigen/core/enum_traits.hpp>   // the JSON machinery
#include <nexigen/core/result.hpp>        // the declaration
namespace nexigen::core {
void to_json(nlohmann::json& j, const ErrorCode code) { mandate::enum_to_json(j, code); }
void from_json(const nlohmann::json& j, ErrorCode& out) noexcept { mandate::enum_from_json(j, out); }
}
```

(log_level analogue). Both were compiled successfully in the prototype.

*Alternative:* companion `*_json.hpp` headers. Rejected: every consumer that serialises would
have to add an include, the public surface grows by one header per type, and the JSON-share
metric would be satisfiable by moving definitions into headers nobody includes — a hole the
metric cannot see. Compiled definitions keep the definitions visible to the linker, which is
what the type's API promises.

*Alternative:* an OBJECT library in core's interface. Rejected: exporting object libraries
through an installed package is more fragile than one small archive, and the packaging change is
one scenario wording.

### D2. The headers keep the engine, not the glue

`result.hpp` and `log_level.hpp` include `core/enum_engine.hpp` (for `EnumTraits`, `enum_name`)
and `<nlohmann/json_fwd.hpp>` (for the declarations), and drop `enum_traits.hpp` and
`nlohmann/json.hpp`. `enum_traits.hpp` is untouched and remains the glue for the enum headers
that keep an inline pair.

### D3. No migration because the definition is linked

A caller of `to_json(ErrorCode)` already has a complete `nlohmann::json` (it must, to pass an
object), so a declaration is enough to compile; the definition comes from `nexigen::core`.
The only requirement is that the program links core, which it does today. No consumer source
changes are needed. One test TU, `tests/core/json_free_vocabulary_test.cpp`, includes
`enum_traits.hpp` explicitly because the umbrella no longer re-exports the glue; its assertions
and behavior are unchanged. The JSON-free gate now checks the full parser only (a
`json_fwd` declaration is allowed), covered by `tests/quality/json_free_gate_test.py`.

### D4. Metric and target follow measurement

Prototype: 402 → 383 of 570 public headers (**70.5 % → 67.2 %**). The budget row is lowered to
67.2 with an interim target of **60 % by 2027-06-30**. The 40 % figure from ADR 0030 is recorded
in ADR 0031 and `TODO.md` as the long-term direction of a module-wide program (227 direct
carriers, mostly one-line enum pairs per header), with the reason it cannot be reached by core
alone.

*Alternative:* keep 40 % and let the date slip silently. Rejected: the metric exists to be
believable.

### D5. Packaging wording

The archive scenario said "the eight compiled modules", which was already stale after
`runtime`. It becomes "the static archive of every compiled module … including core, runtime
and the telemetry, app, exec, hub, recorder, canopen and hardware modules that are built", so
the scenario cannot drift again.

### D6. Verifiable side effects

- `json-free` gate: add both headers to `cmake/json-free-headers.txt`; the gate proves the
  property on every run.
- `header-cost` sample keeps `core/result.hpp`; its median is expected to drop from ~937 ms to
  ~450 ms and the ADR records the new value.
- Coverage: the two units are scored in `core`; the ErrorCode smoke in the core test and the
  LogLevel smoke in `tests/logging/enum_vocabulary_test.cpp` cover them; the floor is
  re-measured, not lowered.

## Risks / Trade-offs

- **[Core stops being header-only]** → intended; the Release archive is 214 KB, the rank and
  the include interface are unchanged, and the packaging scenario is corrected. Link-order risk
  is nil (core has no dependencies).
- **[A consumer relied on the definition being inline in a header-only library]** → it links
  core like everyone else; the packaging test compiles an installed consumer.
- **[The two units are trivial and feel like noise]** → they are the price of a header that
  does not pull the parser; the alternative is companion headers with a worse trade-off (D1).
- **[The metric ceiling move looks like relaxing]** → the ADR records the measured distribution
  and the program needed for 40 %, so the ambition is tracked, not dropped.
- **[Template JSON remains a carrier]** → out of scope by construction; `WorkerThread<Body>` and
  similar stay inline.

## Migration Plan

1. Compare the JSON-free and header-cost gates before the change (recorded in the ADR).
2. Turn `nexigen_core` into a static target with the two units; build all trees; the packaging
   test must pass.
3. Edit the two headers (engine + fwd + declarations); add them to the JSON-free list.
4. Re-measure the budget (share, closure, sample cost) and lower the ceiling; update the target.
5. Docs, ADR 0031, changelog, TODO entry for the module-wide program.
6. Rollback: the header edit and the target change are one commit each; reverting restores the
   inline pair and the INTERFACE target.

## Open Questions

- Whether the module-wide program should use compiled units per module (same pattern) or a
  `*_json.hpp` companion per module (fewer archives, more includes). Decided when it is planned;
  the measured JSON distribution (227 carriers, 155 of them under 120 lines) favours compiled
  units per module.
- Whether `nexigen_core` should also absorb the `runtime`-free helpers (`json_field`,
  `int128`) now that it compiles. Not needed for this change.
