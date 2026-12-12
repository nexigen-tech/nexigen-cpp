# ADR 0031 — Out-of-line JSON for the core vocabulary

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/core/result.hpp`,
  `include/nexigen/core/log_level.hpp`, `src/core/CMakeLists.txt`,
  `src/core/error_code_json.cpp`, `src/core/log_level_json.cpp`,
  `cmake/json-free-headers.txt`, `cmake/header_graph.py`,
  `cmake/check_json_free.py`, `quality/build-budget.tsv`,
  `quality/header-cost.tsv`, `tests/packaging/consumer`, `tests/packaging/smoke_test.sh`
- **Change:** `openspec/changes/json-out-of-line-core`
- **Spec:** `core/json-declarations`, `core/json-free-vocabulary` (modified),
  `packaging` (modified)
- **Gates:** `cmake/check_json_free.py`, `cmake/check_build_budget.py`,
  `cmake/measure_header_cost.py`, `cmake/coverage_report.py`,
  `tests/packaging/smoke_test.sh` (installed consumer)

## Context

ADR 0030 made JSON reachability a budgeted property: 70.5 % of public headers
(402 of 570) reached the full `nlohmann/json.hpp` parser, against a 40 % target
dated 2027-06-30. Two vocabulary headers were the largest single contributors
and the most expensive headers a consumer could include:

| Header | Direct includers | Standalone include |
|---|---:|---:|
| `core/result.hpp` | 143 | 0.89 s |
| `core/log_level.hpp` | 37 | 0.80 s |

Both included the parser only to define a two-line ADL `to_json`/`from_json`
pair for their enum. `Result`, `Status`, `ErrorCode` and `LogLevel` need no
parser; the project rule already says JSON is a cold-path concern.
`nexigen_core` was an INTERFACE target, so the pair had to stay inline there.

## Baseline and prototype

Measured 2026-12-12 with the project flags on `build-release-com` (GCC 15.2.0,
`-fsyntax-only`, three runs; the prototype was a copy of `include/` with the
two headers declaring through `json_fwd` plus two compiled units). "Recorded"
is the number in `proposal.md`; "reproduced" is this tree's re-measurement.

| Fact | Before | Recorded prototype | Reproduced |
|---|---:|---:|---:|
| `core/result.hpp` standalone | 0.90 s | 0.44 s | **0.43 s** |
| `core/log_level.hpp` standalone | 0.89 s | 0.37 s | **0.42 s** |
| `json_reach_share` | 402 / 570 = 70.5 % | 383 / 570 = 67.2 % | **383 / 570 = 67.2 %** |
| `header_closure_over_50` | 23 | 23 | **23** |
| `src/logging/settings.cpp` | 1.28 s | 1.09 s | 1.28 s |
| `src/logging/dropped_stats.cpp` | 0.97 s | 0.95 s | 0.97 s |

The header-level numbers and the metric reproduce. The 1.09 s figure for
`settings.cpp` does **not**: both consumer units include `nlohmann/json.hpp`
themselves, so the copy reached through `result.hpp` was already deduplicated by
`#pragma once` and removing it changes nothing. The proposal's "a JSON-using
consumer improves ~13 %" bullet was therefore corrected: a consumer that
includes the parser is unchanged; the gain is at the header and at consumers
that do not include the parser.

Direct JSON carriers after the split: 224 public non-`detail/`, non-shim
headers include the parser themselves (227 over every header under
`include/nexigen`, including `detail/`), 155 of the 224 are shorter than 120
lines, median 101 lines, spread over every module (`exec` 25, `tracing` 24,
`chrono` 23, `canopen` 21, `metrics` 18, `app` 16, `synchro` 15, `core` 12,
`hw` 11, `contracts`/`hub`/`logging`/`recorder` 10 each, `phm` 9, `sm` 4,
`runtime` 3, `diagnostics` 1).

## Decision

### D1. The vocabulary headers declare; the core library defines

`result.hpp` and `log_level.hpp` include `<nlohmann/json_fwd.hpp>` and
`core/enum_engine.hpp`, drop `nlohmann/json.hpp` and `enum_traits.hpp`, and
declare the pair in `nexigen::core`. The definitions compile in
`src/core/error_code_json.cpp` and `src/core/log_level_json.cpp`, which include
`enum_traits.hpp` for the mandate glue. `enum_traits.hpp` is unchanged and
remains the glue for enum headers that keep an inline pair.

Every consumer already links `nexigen::core`, so no source file outside `core`
changes. A caller of `to_json(ErrorCode)` must have a complete
`nlohmann::json` to pass, so the declaration is enough to compile and the
definition resolves from the archive.

### D2. `nexigen_core` becomes a static library

`src/core/CMakeLists.txt` changes from `add_library(nexigen_core INTERFACE)` to
`STATIC` with the two units, keeps the include directories, compile features and
definitions as usage requirements, keeps `$<BUILD_INTERFACE:nexigen_options>`
and the `nlohmann_json`/`Threads` links, keeps the `EXPORT_NAME core` and the
`FILE_SET HEADERS`, and adds `nexigen_precompile(nexigen_core)`. The installed
package gains one archive and keeps the same target name and header surface; the
config already re-attaches `nlohmann_json::nlohmann_json` after
`find_dependency`.

*Alternative:* companion `*_json.hpp` headers. Rejected: every consumer that
serialises would add an include, the public surface would grow by one header per
type, and the JSON-share metric would be satisfiable by moving definitions into
headers nobody includes — a hole the metric cannot see. Compiled definitions
keep the API visible to the linker, which is what the type promises.

*Alternative:* an OBJECT library attached to core's interface. Rejected:
exporting object libraries through an installed package is more fragile than one
small archive.

### D3. The JSON-free list checks the parser, not the forward declaration

`cmake/json-free-headers.txt` gains both headers. The old list semantics
rejected any `nlohmann` include; `check_json_free.py` and
`header_graph.chain_to_json` now reject only `nlohmann/json.hpp`. A forward
declaration is cheap (ADR 0030 already excludes it from `json_reach_share`) and
is the only way to declare an alias type such as `nlohmann::json` without
defining it. The four hot-path vocabulary headers on the list are unaffected:
they still include no nlohmann header at all.

### D4. The metric follows the measurement; 40 % becomes a program

The measured share is 67.2 %, so the budget ceiling drops from 70.5 to 67.2 and
the dated target becomes **60 % by 2027-06-30**. The earlier 40 % ambition is
kept in `TODO.md` as the long-term direction of a module-wide program: converting
one enum pair is cheap, but reaching 40 % means removing the parser from roughly
155–170 of the 224 remaining carriers, module by module, with the same
declared-in-header / compiled-in-library split. It is not reachable by `core`
alone, and leaving a 40 % date nobody planned for would make the metric
unbelievable.

Adding the two units also lowers `header_ratio` from 1.60113 to 1.59218
(570 headers / 358 translation units). The row is a reference with no dated
target but is shrink-only, so the ceiling is lowered with the change.

### D5. Packaging wording follows the count

`openspec/specs/packaging/spec.md` said "the static archives for the eight
compiled modules". The count was already stale after `runtime` and would miss
`core`; the scenario now says "the static archive of every compiled module …
including `core`, `runtime` and the telemetry, app, exec, hub, recorder, canopen
and hardware modules that are built".

## Measurements after the change

`cmake/measure_header_cost.py --build-dir build-release-com`, 2026-12-12,
three runs per sample:

| Header | Before | After | p95 |
|---|---:|---:|---:|
| `core/result.hpp` | 937.0 ms | **457.0 ms** | 457.9 ms |

Sample median 886.8 ms (was 923.0 ms), sample p95 4 290.5 ms (was 4 259.0 ms);
the p95 moves within run noise. `json_reach_share` 383 / 570 = 67.2 %,
`header_closure_over_50` 23, `public_headers` 570 (unchanged).

## Non-Goals

- Converting the other 224 direct carriers in this change.
- Splitting `enum_traits.hpp` (measured earlier: no header includes it without
  already including the parser, so the split buys nothing on its own).
- Changing any type, namespace, signature, JSON output or runtime behaviour.
- Making `nexigen_core` configurable, moved between ranks, or merged with
  `runtime`.

## Consequences

- The two widest vocabulary headers halve their standalone cost and leave the
  JSON-reach population; a consumer that does not parse JSON stops paying for
  the parser.
- `core` is no longer header-only. The archive is small, the rank and include
  interface are unchanged, and the packaging smoke test compiles an installed
  consumer that calls `to_json`/`from_json` on `ErrorCode`.
- The JSON-free gate now states its real guarantee (no parser); the vocabulary
  headers that need no nlohmann header at all keep that stronger property by
  construction.
- The 60 % interim target is reachable by the recorded module program; the 40 %
  direction is tracked in `TODO.md` and this ADR instead of an unmet date.
