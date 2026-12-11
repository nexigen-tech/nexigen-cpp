# Design

## Context

See `proposal.md` for the measurements and the honest bound on the gain. Facts
that shape the approach:

- JSON enters `core` through exactly three headers: `result.hpp` (ErrorCode JSON
  pair, includes `serialization_mandate.hpp`), `enum_traits.hpp` (engine **and**
  `enum_to_json` / `enum_from_json` / `read_enum` / `read_optional_enum` in one
  file) and `serialization_mandate.hpp` (generic formatter and `to_string`
  machinery). The engine itself needs no JSON.
- The mandate (project context 9–11) requires per-type `to_json`/`from_json` in the
  type's own namespace. For an enum, `[basic.lookup.argdep]` gives a one-element
  associated-namespace set, so a generic pair hosted at `nexigen::` is unreachable
  through ADL; each enum therefore defines its own inline pair, whose body
  instantiates `mandate::enum_to_json` and needs a complete `nlohmann::json`. This
  is why 247 headers include JSON directly and why only 42 can become JSON-free.
- In-tree targets use a precompiled header (`core/pch.hpp`, change
  `speedup-validation-loop`) that parses `nlohmann/json.hpp` once per target and
  carries the GCC `-Wnull-dereference` waiver. A small unit compiles in about
  1.2 s with it. The PCH stays; this change does not touch it.
- There is one precedent for a forward-declared JSON dependency:
  `logging/dropped_stats.hpp` includes `<nlohmann/json_fwd.hpp>`.
- `core` is 100 % header-only (no `src/core/`), and `nexigen_core` is an INTERFACE
  target.

## Baseline analysis and measurements

Implementation re-run on 2026-12-11 (authoritative; the proposal expected 42):

- `python3 cmake/json_free_candidates.py --list` prints **42** headers whose
  closure reaches `nlohmann` only through `result.hpp`, `enum_traits.hpp` and
  `serialization_mandate.hpp` and whose own code does not use JSON. Per-module
  split: `core=10`, `chrono=8`, `exec=7`, `com=4`, `logging=4`, `phm=3`,
  `hw=2`, `canopen=1`, `diagnostics=1`, `metrics=1`, `tracing=1`.
- `python3 cmake/json_free_candidates.py --cycles` reports the one file-level
  cycle this change removes: `nexigen/core/result.hpp ->
  nexigen/core/serialization_mandate.hpp`.

Compile baseline, g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0, 2026-12-11,
`-std=c++23 -fsyntax-only -DJSON_NOEXCEPTION=1 -D_GNU_SOURCE
-D_POSIX_C_SOURCE=200809L -fno-exceptions -fno-rtti`, project `include/` plus
the pinned nlohmann include directory; best of three runs:

| Translation unit | Wall time | Peak RSS |
|---|---:|---:|
| `#include <nexigen/core/result.hpp>` | 0.86 s | 290 MB |
| `#include <nexigen/core/spsc_ring_buffer.hpp>` | 0.79 s | 296 MB |
| `#include <nexigen/core/thread_management.hpp>` | 0.98 s | 314 MB |
| `#include <nexigen/chrono/timestamp.hpp>` | 0.83 s | 289 MB |
| `src/logging/dropped_stats.cpp` with target PCH | 0.53 s | 244 MB |
| `src/chrono/kalman2.cpp` with target PCH | 0.45 s | 227 MB |

The two `.cpp` units use the exact `build-verify` compile command with
`-fsyntax-only` substituted for `-o ... -c`, so the target PCH is in force.

### Go/no-go (2026-12-11)

Decision: **go**. The script finds 42 migratable headers (threshold D5 is 30).
A prototype that replaces the carrier include in copies of the hot-path headers
measured, with the same flags and best of three:

| Prototype header | Before | After |
|---|---|---|
| `core/spsc_ring_buffer.hpp` | 0.79 s / 296 MB | 0.14 s / 77 MB |
| `chrono/timestamp.hpp` | 0.83 s / 289 MB | 0.36 s / 124 MB |

Group 4 proceeds.

### After migration (2026-12-11)

Same compiler, flags and include paths; best of three:

| Translation unit | Before | After |
|---|---|---|
| `core/result.hpp` (umbrella, unchanged) | 0.86 s / 290 MB | 0.88 s / 289 MB |
| `core/spsc_ring_buffer.hpp` | 0.79 s / 296 MB | 0.15 s / 75 MB |
| `core/thread_management.hpp` | 0.98 s / 314 MB | 0.38 s / 125 MB |
| `chrono/timestamp.hpp` | 0.83 s / 289 MB | 0.36 s / 124 MB |
| `src/logging/dropped_stats.cpp` (PCH) | 0.53 s / 244 MB | 0.52 s / 244 MB |
| `src/chrono/kalman2.cpp` (PCH) | 0.45 s / 227 MB | 0.45 s / 226 MB |

The umbrella is unchanged, as intended; the standalone light headers drop by
4–7×. The two PCH units do not move, which is the measured bound the proposal
stated: in-tree compilation is amortised by the target PCH, so the gain is
structural (JSON-free hot paths, removed cycle, external consumers) rather than
a full-rebuild speedup.

The final `cmake/json-free-headers.txt` holds 31 headers. The migration also
made `serialization_mandate.hpp` JSON-free (its nlohmann include was unused),
which shrank the post-split candidate set from 42 to 33 before the batches; the
six seed headers, the 33 candidates and the split-out `thread_management`
vocabulary cover the final list.

## Goals / Non-Goals

**Goals:**

- Remove the only file-level include cycle.
- Give the vocabulary and hot-path headers a JSON-free include path and keep it
  JSON-free by a mechanical check.
- Keep `result.hpp` and `enum_traits.hpp` source- and behavior-compatible.

**Non-Goals:**

- Out-of-line enum JSON. See D6.
- Changing `pch.hpp`, `JSON_NOEXCEPTION`, the nlohmann pin, or any JSON/wire format.
- Making every header JSON-free; 205 headers legitimately define JSON.
- A guarantee of a specific full-rebuild speedup (see D5 and the go/no-go task).

## Decisions

### D1. Delete the vestigial back-include

`serialization_mandate.hpp` loses `#include <nexigen/core/result.hpp>`. The
experiment in the proposal shows `result.hpp`, `enum_traits.hpp` and
`serialization_mandate.hpp` each compile standalone without it. Any translation unit
that relied on the mandate header to bring `ErrorCode` transitively is found by the
full build (48 files include the mandate header); the fix is an explicit include.
*Alternative:* keep the include and break the cycle in `result.hpp`. Rejected: the
mandate is the lower-level machinery; `result.hpp` already depends on it, not the
reverse.

### D2. Split `enum_traits.hpp` additively: `enum_engine.hpp` + the existing header

`enum_engine.hpp` takes the JSON-free engine (`EnumTraits` primary template, concept,
`enum_name`, `enum_value`). `enum_traits.hpp` becomes: include the engine, include
`nlohmann/json.hpp`, define the JSON glue. No existing include changes, so the 113
files using the glue keep compiling.
*Alternative:* make `enum_traits.hpp` the light engine and add `enum_json.hpp` for the
glue. Cleaner naming, but it forces a one-time edit of 113 files with a shim story;
rejected for this change, revisitable once the gate exists.

### D3. `error_code.hpp` owns `ErrorCode` and the `Result`/`Status` aliases

One new header: the enum, `EnumTraits<ErrorCode>` (from `enum_engine.hpp`),
`to_string`, `from_string`, `Result`, `Status`. The aliases live with the type they
default to, per the file-per-entity rule ("aliases get no header of their own").
`result.hpp` keeps its name and becomes the umbrella: `#include <error_code.hpp>`,
the JSON pair, the mandate include, the formatter that `serialization_mandate`
supplies generically. The enum, its names and its numeric values do not move in
meaning; the append-only contract and the `static_assert` name pins stay.
A translation unit that formats or JSON-serialises an `ErrorCode` but includes only
`error_code.hpp` fails to compile: nlohmann reports a missing `to_json`, and
`std::format` has no formatter. That is a loud, immediate error, never a silent
behavior change.

### D4. The gate is a transitive-closure check over a list

`cmake/check_json_free.py` reads `cmake/json-free-headers.txt`, builds the include
graph from `#include <nexigen/...>` lines (the same scan the layering gate uses),
and runs a BFS from each listed header looking for any `nlohmann/` include. Output:
`header: reaches nlohmann via a -> b -> c (nlohmann/json.hpp)`. A list beats a
directory rule because most headers legitimately carry JSON; the list is the
explicit contract and only grows. It runs in `scripts/run-quality-gates.sh`, CI and
CTest like `check_layering.py`.
*Alternative:* a compile-only target with no nlohmann include path. It proves the
property more strongly but needs a second compile of every listed header and a
separate target set per module; kept as a possible later strengthening for the core
subset only.

### D5. Migration by script, not by hand

A one-off script lists the headers whose only JSON path is through the three carriers
(42 today; a re-run at implementation time is authoritative) and rewrites their
`#include <nexigen/core/result.hpp>` to `error_code.hpp` and
`enum_traits.hpp` to `enum_engine.hpp`. Headers that use `std::format(ErrorCode)` or
JSON are left on the umbrella by the compiler: they fail to build until fixed. The
migration is batched by module and each batch is green on all trees before the next.

A go/no-go task runs first: it records the baseline and the prototype numbers (preprocessed
lines and wall time of representative units with and without PCH) in `design.md`. If
fewer than 30 headers can migrate, or the hot-path units show no measurable change, the
change stops after D1–D4 (cycle removed, light headers and gate in place, no migration).

### D6. Out-of-line enum JSON was explored and deferred

Declaring each enum's pair with `json_fwd.hpp` and defining it in a compiled unit
would make about 200 more headers JSON-free. It requires a compiled `core` (today
header-only INTERFACE), a per-module definition list, a macro or generator to keep
the one-liner cost, and an amendment of mandate 10 ("ADL-discoverable, inline-friendly").
It also moves cold-path code behind a link boundary. The gain is mostly compile time
that the PCH already hides in-tree. Deferred; the list-and-gate mechanism built here
is the prerequisite if it is ever pursued.

### D7. Installed package

`install(DIRECTORY include/nexigen ...)` installs every header, so `error_code.hpp` and
`enum_engine.hpp` ship automatically. The packaging smoke test gets one translation
unit that includes only `error_code.hpp` and is compiled with the nlohmann include
directory removed from its flags, to prove the property for an external consumer.

### D8. Split the thread-management JSON glue out of the hot-path header

`thread_management.hpp` serves a hot path but also defined the JSON pairs for
`CpuSet`, `SchedulingPolicy`, `ThreadApplyMode`, `ThreadSpec` and
`ThreadApplyReport`, plus the all-or-nothing parsers. A header that names
`nlohmann` directly cannot join the list, so the header had to shed that block
rather than merely rewrite a carrier include.

The JSON block moved to `core/thread_management_json.hpp`. The main header
keeps the vocabulary, `to_string` and the application path, includes
`serialization_mandate.hpp` for the generic formatter, and stays JSON-free.
Consumers that serialize or parse these types include the JSON header:
`core/settings_io.hpp` (which covers the settings units), `core/worker_thread.hpp`,
the chrono/metrics/tracing daemon configs, the phm and sm manifests, and the
synchro/videoview config units — all found by the full build. The cost is one
extra include for cold-path consumers; the hot-path header loses the JSON
weight it used to carry.

## Risks / Trade-offs

- **[A TU relied on `result.hpp` for ErrorCode formatting/JSON after migrating to the
  light header]** → compile error, found by building all trees; fixed by including
  the umbrella. Batches are small and per module.
- **[A header on the list regresses]** → the gate fails with the include chain; the
  fix is to drop the JSON include or to move the type off the list with an ADR.
- **[Gain below expectation]** → bounded by design in the go/no-go task; the cycle and
  the guard have value on their own and cost little.
- **[More header names to learn]** → `docs/agents/architecture-rules.md` gets one rule:
  hot-path headers include `error_code.hpp`, not `result.hpp`; the `result.hpp`
  comment points at both.
- **[ODR / ABI]** → none: no definition is added, removed or changed, only moved
  between headers; the `ErrorCode` underlying type and enumerator values are untouched.

## Migration Plan

1. Measure and record the baseline; decide go/no-go.
2. Remove the back-include (D1), add `enum_engine.hpp` and `error_code.hpp`, rewire
   `result.hpp` and `enum_traits.hpp` (D2, D3). Build all trees.
3. Add the gate and list with the core subset (D4), wire it into runner, CI, CTest.
4. Migrate batch by batch (D5), each batch adding its headers to the list.
5. Re-measure, write ADR 0016, update docs.
6. Rollback: every step is a self-contained commit; reverting step 4 leaves the light
   headers and the gate with a shorter list.

## Open Questions

- Whether to rename for symmetry later (`enum_traits.hpp` as the light engine,
  `enum_json.hpp` for the glue). It does not change specs or tasks and can follow once
  the gate protects the light set.
- Whether `diagnostic_*` and `log_level` should get the same light/JSON split. They
  define JSON pairs by mandate and are therefore out of this change's list.
