# ADR 0016 — JSON-free core vocabulary and the listed-header gate

- **Status:** Accepted
- **Date:** 2026-12-11
- **Scope:** `include/nexigen/core/`, `cmake/check_json_free.py`,
  `cmake/json-free-headers.txt`, `cmake/json_free_candidates.py`
- **Change:** `openspec/changes/slim-result-header`

## Context

`core/result.hpp` was the most-included header in the tree (265 direct
includers) and pulled all of `nlohmann/json.hpp` into every consumer, through
three core headers: `result.hpp`, `enum_traits.hpp` and
`serialization_mandate.hpp`. A hot-path unit that only returns a `Result` paid
about 0.86 s and 290 MB per standalone translation unit, exactly the cost of
JSON, although it never serialised anything. The same three headers held the
only file-level include cycle in the graph: `result.hpp` included
`serialization_mandate.hpp`, which included `result.hpp` back. Nothing stopped
a hot-path header from re-acquiring JSON through the convenient umbrella.

The mandate requires every public enum and struct to define an inline
`to_json`/`from_json` in its own namespace. A closure analysis over `include/`
therefore found 247 headers that legitimately include JSON directly; only 42
could become JSON-free by moving their carrier include. That is the honest
bound: this is a structural change, not a tree-wide compile-time win. In-tree
targets use `core/pch.hpp`, so a small compiled unit already takes about
0.5 s; the PCH hides most of the full-rebuild gain.

## Decision

### Break the cycle and free `serialization_mandate.hpp`

`serialization_mandate.hpp` no longer includes `result.hpp`. Its
`nlohmann/json.hpp` include was unused (the header defines the generic
formatter and `to_string` only), so removing it also made the mandate machinery
JSON-free. `result.hpp` still includes the mandate, so the umbrella keeps the
same surface.

### Split the enum engine from the JSON glue

`core/enum_engine.hpp` owns `EnumTraits`, `enum_name` and `enum_value` and has
no JSON dependency. `core/enum_traits.hpp` includes the engine and keeps the
ADL glue (`enum_to_json`, `enum_from_json`, `read_enum`,
`read_optional_enum`). The 113 files that use the glue compile unchanged.

### `error_code.hpp` owns the vocabulary; `result.hpp` is the umbrella

`core/error_code.hpp` declares `ErrorCode`, `EnumTraits<ErrorCode>`,
`to_string`, `from_string`, `Result` and `Status`. `core/result.hpp` includes
it, keeps the `ErrorCode` JSON pair, and re-exports the mandate machinery.
A translation unit that formats or serialises an `ErrorCode` while including
only `error_code.hpp` fails to compile (missing formatter or `to_json`); that is
the intended loud boundary.

### Split the thread-management JSON glue

`core/thread_management.hpp` served a hot path but also defined the JSON pairs
for `CpuSet`, `SchedulingPolicy`, `ThreadApplyMode`, `ThreadSpec` and
`ThreadApplyReport`, plus the parsers. Those moved to
`core/thread_management_json.hpp`; the main header now includes
`serialization_mandate.hpp` for the formatter and stays JSON-free. Consumers
that serialise or parse those types include the JSON header. This was required
to put `thread_management` on the list without weakening the rule.

### The list is the contract; a closure gate enforces it

`cmake/json-free-headers.txt` names headers relative to `include/nexigen/`.
`cmake/check_json_free.py` builds the project include graph and fails, naming
the shortest chain, when a listed header reaches any `nlohmann` include; a
listed path that no longer exists fails as stale. The check runs in
`scripts/run-quality-gates.sh`, CI next to the layering step, and as the
`nexigen_json_free_gate` CTest entry. `nexigen_json_free_gate_selftest` covers
the failure modes and the runner wiring.

A list beats a directory rule because most headers legitimately carry JSON.
Adding a header is a deliberate act: rewrite its carrier include, build all
trees, then add the line. Removing JSON from a listed header is always safe;
adding it is a reviewed edit.

### Out-of-line enum JSON is deferred (D6)

Declaring each enum's pair with `json_fwd.hpp` and defining it in a compiled
unit would make roughly 200 more headers JSON-free. It needs a compiled `core`
(today header-only INTERFACE), a per-module definition list, a macro or
generator for the one-liner, and an amendment of mandate 10. The gain is mostly
compile time the PCH already hides. Deferred; the list-and-gate mechanism is
its prerequisite.

### Installed package

`install(DIRECTORY include/nexigen ...)` ships both new headers. The packaging
consumer has a unit that includes only `error_code.hpp` and is compiled without
the nlohmann include directory, proving the property for an external consumer.

## Measurements

g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0, 2026-12-11, `-std=c++23 -fsyntax-only`,
`-DJSON_NOEXCEPTION=1 -D_GNU_SOURCE -D_POSIX_C_SOURCE=200809L
-fno-exceptions -fno-rtti`, best of three:

| Translation unit | Before | After |
|---|---|---|
| `core/result.hpp` (umbrella) | 0.86 s / 290 MB | 0.88 s / 289 MB |
| `core/spsc_ring_buffer.hpp` | 0.79 s / 296 MB | 0.15 s / 75 MB |
| `core/thread_management.hpp` | 0.98 s / 314 MB | 0.38 s / 125 MB |
| `chrono/timestamp.hpp` | 0.83 s / 289 MB | 0.36 s / 124 MB |
| `src/logging/dropped_stats.cpp` (PCH) | 0.53 s / 244 MB | 0.52 s / 244 MB |
| `src/chrono/kalman2.cpp` (PCH) | 0.45 s / 227 MB | 0.45 s / 226 MB |

The umbrella is intentionally unchanged; the standalone light headers drop by
4–7×. The PCH units do not move, which is the documented bound. The final list
holds 31 headers: the six seeded hot-path/vocabulary headers, the migrated
candidates, and `thread_management` after its JSON split.

## Consequences

- The include graph has no file-level cycle (`json_free_candidates.py --cycles`
  reports none).
- `core/error_code.hpp` and `core/enum_engine.hpp` are public, installed, and
  usable with no nlohmann directory on the include path.
- The umbrella `result.hpp` and `enum_traits.hpp` keep their behavior; existing
  callers compile unchanged.
- `docs/agents/architecture-rules.md` rule 5.4 makes the light-header rule
  **[now]**, and `docs/agents/quality-gates.md` documents list membership.
- Follow-up (no new decision): rename `enum_traits.hpp` to the light engine and
  introduce `enum_json.hpp` for the glue once the gate has protected the light
  set for a release; revisit out-of-line enum JSON only with new measurements.
- No runtime behavior, wire format, ABI, allocation or hot-path path changes.
