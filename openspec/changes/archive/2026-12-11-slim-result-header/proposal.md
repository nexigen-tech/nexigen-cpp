# Proposal

## Why

`core/result.hpp` is the most-included header in the tree (265 direct includers)
and it drags the whole of `nlohmann/json.hpp` into every one of them, through
three core headers that include JSON: `result.hpp`, `enum_traits.hpp` and
`serialization_mandate.hpp`. Measured on 2026-12-10 with GCC, `-std=c++23
-fsyntax-only`, no PCH:

| Translation unit | Wall time | Peak memory |
|---|---:|---:|
| `#include <expected>` | 0.02 s | 28 MB |
| `#include <nexigen/core/result.hpp>` | 0.86 s | 297 MB |
| `#include <nlohmann/json.hpp>` | 0.85 s | 293 MB |

`result.hpp` therefore costs exactly as much as JSON itself, although a hot-path
header that only returns a `Result` never touches JSON. This contradicts the
project rule that `nlohmann::json` is cold-path only and must stay off real-time
code, and it makes an installed consumer who never serialises anything pay the
JSON parse in every translation unit.

Two further defects sit in the same three headers:

- **An include cycle.** `result.hpp` includes `serialization_mandate.hpp`, which
  includes `result.hpp` back ("Status/ErrorCode vocabulary only"). It is the only
  file-level cycle in the whole include graph, in the most-included header. A
  read-only experiment (copy of `include/`, the back-include deleted) compiles
  `result.hpp`, `enum_traits.hpp` and `serialization_mandate.hpp` standalone with
  `-Wall -Wextra`: the include is vestigial, nothing in the mandate header uses
  `ErrorCode`, `Status` or `Result`.
- **No guard.** Nothing stops a header on a hot path from re-acquiring JSON
  through a convenient `#include <nexigen/core/result.hpp>`.

### What this change can and cannot deliver

Honest scope matters here. A closure analysis over the 614 headers in `include/`
shows that 247 of them include `nlohmann/json.hpp` directly, by design: the
serialisation mandate requires every public enum and struct to define an inline
`to_json`/`from_json` in its own namespace. Slimming the three core carriers
therefore makes **42 candidate headers (7 %)** JSON-free (11 in `core`, 8
`chrono`, 6 `exec`, 4 `com`, 4 `logging`, 3 `phm`, 2 `hw`, and one each in
`canopen`, `diagnostics`, `metrics`, `tracing`; `result.hpp` and
`enum_traits.hpp` stay JSON-carrying as umbrellas, while
`serialization_mandate.hpp` becomes JSON-free because its nlohmann include is
unused; the authoritative re-run and the final 31-header list are recorded in
`design.md`), not most of the tree. Among them are the hot
path and widely included ones: `core/spsc_ring_buffer`, `shard_pool`,
`thread_management` (fan-in 67), `affinity`, and `chrono/timestamp` (fan-in 49). The in-tree build
already amortises JSON with a per-target PCH (`core/pch.hpp`): a small compiled
unit such as `src/logging/dropped_stats.cpp` takes 1.2 s with PCH, so this change
will **not** be a large reduction of full-rebuild time. Its value is structural:
a cycle removed, a hot-path vocabulary that is JSON-free by construction and
checked, and consumers outside the tree who can include `ErrorCode` without
JSON. A go/no-go measurement at the start of the task list keeps the migration
proportional to the measured gain.

## What Changes

- Delete the vestigial `#include <nexigen/core/result.hpp>` from
  `serialization_mandate.hpp`, breaking the only file-level include cycle.
- Split the JSON-free part of `core/enum_traits.hpp` (the `EnumTraits` engine,
  `enum_name`, `enum_value`) into a new `core/enum_engine.hpp`. `enum_traits.hpp`
  keeps its current contents by including the engine and adding the JSON glue
  (`enum_to_json`, `enum_from_json`, `read_enum`, `read_optional_enum`), so the
  113 files that use the glue compile unchanged.
- Add `core/error_code.hpp`: `ErrorCode`, `EnumTraits<ErrorCode>`, `to_string`,
  `from_string`, and the `Result` / `Status` aliases. JSON-free. `core/result.hpp`
  becomes the umbrella: it includes `error_code.hpp` and keeps providing
  everything it provides today (ErrorCode JSON pair, formatter, mandate machinery).
- Add a **JSON-free header list** (`cmake/json-free-headers.txt`) and a gate
  (`cmake/check_json_free.py`) that fails when the transitive project-include
  closure of a listed header contains `nlohmann`.
- Migrate the 42 candidate headers that become JSON-free (computed by script;
  the final list is recorded in `design.md` after the thread-management JSON
  split) to include `error_code.hpp` / `enum_engine.hpp` instead of the
  umbrella, and add them to the list. `.cpp` files and headers that need JSON
  are untouched.
- Record the measured before/after numbers in `docs/adr/0016-json-free-vocabulary.md`
  and add the hot-path rule to `docs/agents/architecture-rules.md`.

Non-goals: moving per-enum `to_json`/`from_json` out of line behind
`json_fwd.hpp` (it would make 200+ headers JSON-free but needs a compiled `core`
and a change to mandate 10; explored and deferred in `design.md`), removing JSON
from `pch.hpp`, changing any wire or JSON format.

## Capabilities

### New Capabilities

- `core/json-free-vocabulary`: which core headers form the JSON-free vocabulary,
  that their include closure never reaches `nlohmann`, that the umbrella header
  keeps today's behavior, and how the property is checked.

### Modified Capabilities

None. The existing `core/result` requirements (error codes, naming, parsing, JSON
serialization, formatter) keep holding through the umbrella `result.hpp`; no
requirement text changes.

## Impact

- **Performance / latency / memory:** none at run time. Only declarations move
  between headers; no function body, layout or inlining decision changes, no
  allocation, no atomic, no ns-gate affected. Compile time: standalone inclusion
  of the JSON-free headers drops from about 0.86 s / 297 MB to about 0.02–0.05 s;
  the in-tree effect is bounded by the PCH and recorded by the go/no-go task.
- **Observability:** none. No runtime event, metric or log. The new gate reports on
  the tree only (same decision as ADR 0015; no `OBS-*` scenario applies).
- **APIs:** additive. `core/result.hpp` and `core/enum_traits.hpp` keep their
  contents; `core/error_code.hpp` and `core/enum_engine.hpp` are new public headers
  installed with `include/nexigen`.
- **Code:** `core/` (three headers touched, two added), 42 headers in
  `core`, `chrono`, `exec`, `com`, `logging`, `phm`, `hw`, `canopen`,
  `diagnostics`, `metrics`, `tracing` switch their include; `cmake/check_json_free.py`,
  `cmake/json-free-headers.txt`, `scripts/run-quality-gates.sh`, `.github/workflows/ci.yml`,
  `tests/CMakeLists.txt`, `tests/core/`.
- **Docs:** `docs/adr/0016-json-free-vocabulary.md`, `docs/agents/architecture-rules.md`,
  `docs/agents/quality-gates.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`.
