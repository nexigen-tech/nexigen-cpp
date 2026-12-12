# Proposal

## Why

`header-cost-metrics` (ADR 0030) made JSON reachability an enforced target: **70.5 %** of public
headers (402 of 570) currently reach the full `nlohmann/json.hpp`, with a target of 40 % by
2027-06-30. The two most-included vocabulary headers are the biggest single contributors to
that share and to the measured include cost:

| Header | Direct includers | Standalone include |
|---|---:|---:|
| `core/result.hpp` | 143 | **0.89 s** |
| `core/log_level.hpp` | 37 | **0.80 s** |

Both include `nlohmann/json.hpp` only to define a two-line ADL pair (`to_json`/`from_json`) for
their enum. Nothing about `Result`, `Status`, `ErrorCode` or `LogLevel` needs the parser; the
project's own rule says JSON is a cold-path concern.

This change is the "out-of-line" step for that core vocabulary: the headers declare the JSON
pair with `<nlohmann/json_fwd.hpp>` and include `enum_engine` (which already exists from
`slim-result-header`), and the definitions are compiled into the core library.

## Prototype (measured 2026-12-12)

A copy of `include/` was edited the way the change would edit it (the two headers declare with
`json_fwd` and include `enum_engine` instead of `enum_traits`; the bodies moved to two
translation units that were compiled successfully with the project flags):

| Measurement | Before | After (prototype) |
|---|---:|---:|
| `#include <nexigen/core/result.hpp>` standalone | 0.89 s | **0.44 s** (−51 %) |
| `#include <nexigen/core/log_level.hpp>` standalone | 0.80 s | **0.37 s** (−54 %) |
| `json_reach_share` (public headers reaching full JSON) | 402 / 570 = **70.5 %** | 383 / 570 = **67.2 %** |
| `header_closure_over_50` | 23 | 23 |
| `src/logging/settings.cpp` (a JSON-using consumer) | 1.26 s | 1.09 s |
| `src/logging/dropped_stats.cpp` (includes JSON itself) | 0.94 s | 0.95 s |

The reproduction (ADR 0031) confirms the header, share and closure numbers, but
not the `settings.cpp` row: that unit includes `nlohmann/json.hpp` itself, so the
duplicate include through `result.hpp` was already deduplicated and its time is
unchanged (1.28 s both before and after). The gain is at the header and at
consumers that do not parse JSON.

Two conclusions the change must own:

1. **The split works and is cheap**: two small units, no consumer migration (the definition
   is in the library, a declaration is enough to compile and the linker resolves it), and the
   two most-included vocabulary headers halve their cost.
2. **It does not reach the 40 % target.** 227 public headers include the parser directly to
   define their own per-type pair, spread across every module. Getting to 40 % means converting
   roughly 170 of them — a separate, module-wide program. This change therefore lowers the
   `json_reach_share` ceiling to the measured 67.2 % and records an interim target of 60 % by
   2027-06-30, with 40 % kept as the long-term direction in the ADR and `TODO.md`.

## What Changes

- `core/result.hpp` and `core/log_level.hpp` stop including `nlohmann/json.hpp` and
  `core/enum_traits.hpp`; they include `core/enum_engine.hpp` and `<nlohmann/json_fwd.hpp>` and
  declare the JSON pair.
- **`nexigen_core` becomes a compiled library** with two units,
  `src/core/error_code_json.cpp` and `src/core/log_level_json.cpp`, which include
  `enum_traits` for the machinery and define the pair in `namespace nexigen::core`.
- `enum_traits.hpp` is unchanged: it remains the JSON glue for the enum headers that keep an
  inline pair; it is no longer pulled by the two vocabulary headers.
- `quality/build-budget.tsv`: `json_reach_share` ceiling 70.5 → 67.2, target 40 → 60 dated
  2027-06-30; the ADR records the 40 % long-term direction and what it requires.
- `cmake/json-free-headers.txt` gains the two headers (the gate already proves they never
  reach the parser), and `cmake/header-cost-sample.txt` keeps `core/result.hpp` with the new
  expectation recorded in the ADR.
- The packaging spec's archive scenario says "the static archives for the eight compiled
  modules"; with core compiled the number is stale (it was already stale after `runtime`), so
  the scenario is reworded to "every compiled module".
- ADR (next free number), architecture rules, changelog.

Not changing: any type, namespace, signature, JSON output or behavior; the other 227 JSON
carriers; `enum_traits`; the metric definitions.

## Capabilities

### New Capabilities

- `core/json-declarations`: a vocabulary header declares its JSON surface with a forward
  declaration and never pulls the parser; the definitions are compiled in the module's library;
  ADL and output are unchanged.

### Modified Capabilities

- `core/json-free-vocabulary`: the JSON-free list now checks the full parser only; a
  `json_fwd` forward declaration is allowed, so a compiled vocabulary pair can stay on the
  list while a listed hot-path header still reaches no nlohmann header at all.
- `packaging`: the archive scenario is corrected from "eight compiled modules" to "every
  compiled module", because the count is stale (it missed `runtime` and now would miss `core`).

## Impact

- **Performance / latency / memory:** none at run time. Two tiny cold-path functions move
  between translation units; no hot-path code, no allocation, no atomic.
- **Compile time (measured):** standalone `result.hpp` 0.89 → 0.44 s, `log_level.hpp`
  0.80 → 0.37 s; a consumer that includes the parser itself is unchanged (measured),
  while a consumer that does not parse JSON stops paying for it.
- **Observability:** none.
- **APIs:** no signature change. A consumer that used `to_json`/`from_json` on `ErrorCode` or
  `LogLevel` compiles as before and now resolves the definition from `nexigen::core`, which
  every consumer already links.
- **Packaging:** `nexigen_core` gains an archive; the installed tree gains one file and the
  export gains the same target (already exported). The `nexigen_core` INTERFACE usage
  requirements (include dirs, definitions) stay.
- **Code:** `include/nexigen/core/{result,log_level}.hpp`, `src/core/CMakeLists.txt`,
  `src/core/{error_code_json,log_level_json}.cpp`, `cmake/json-free-headers.txt`,
  `cmake/header_graph.py`, `cmake/check_json_free.py`, `cmake/header-cost-sample.txt`,
  `cmake/check_configure_baseline.py`, `quality/build-budget.tsv`,
  `tests/quality/json_free_gate_test.py`,
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv`,
  `tests/packaging/smoke_test.sh`, `tests/packaging/consumer/`,
  `openspec/specs/packaging/spec.md`.
- **Docs:** ADR (next free number), `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, `CHANGELOG.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`.

## Measured effect

- The two widest vocabulary headers halve their include cost and leave the JSON-share
  population.
- The metric ceiling moves to the measured 67.2 % with an interim target that this change
  makes reachable; the 40 % direction gains a named program instead of a date nobody planned
  for.
