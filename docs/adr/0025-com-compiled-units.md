# ADR 0025 — Compiled `com` vocabulary and the transport split

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/com/`, `src/com/`, `cmake/com-groups.tsv`,
  `cmake/com-vocabulary-baseline.tsv`, `cmake/check_com_dependencies.py`,
  `cmake/header-closure-budget.tsv`
- **Change:** `openspec/changes/com-compiled-units`

## Context

`nexigen::com` is 71 public headers and 91 % header code: 10 774 header lines
against 963 in `src/`. The cost of including a header is dominated by two heavy
dependencies, not by `com` itself: `nlohmann/json.hpp` costs about 0.85 s and
`iox2/iceoryx2.hpp` about 0.68 s standalone, with the project flags
(`-std=c++23 -fsyntax-only -DJSON_NOEXCEPTION=1 -D_GNU_SOURCE
-D_POSIX_C_SOURCE=200809L -fno-exceptions -fno-rtti`, g++ 15.2.0, best of three).

Two separate problems hide behind the headline number:

1. **Vocabulary headers carry dependencies they do not use.** `com::Error` is an
   enum with a `to_json`; `com/pubsub/error.hpp` costs 0.87 s and is included by
   41 files. `com::EventId` is a two-field struct but includes the whole
   iceoryx2 header. A consumer that only names the type pays the parser or the
   transport.
2. **`com` cannot become "compiled" wholesale.** 62 of the 71 headers carry
   template bodies (`publisher<T>`, `subscriber<T>`, `field<T>`, `event<T>`,
   `server<T>`, …); moving them to `.cpp` would break every user. What can be
   compiled is the non-template body: the 9 plain headers and the JSON/format
   definitions embedded in the vocabulary headers.

The useful boundary is therefore not "templates to `.cpp`". It is: vocabulary
headers must not drag the transport or the JSON parser and their non-template
definitions are compiled; transport templates keep the transport dependency by
necessity, with a recorded closure ceiling.

## Baseline

Measured on 2026-12-12 for the standalone inclusion of each header (closure is
the number of distinct project headers reached transitively, excluding the
header itself; includers are the direct `#include` sites in `include/`, `src/`
and `tests/`):

| Header | Lines | Closure | Includers | Standalone time |
|---|---:|---:|---:|---:|
| `com/pubsub/error.hpp` | 149 | 2 | 41 | 0.87 s |
| `com/pubsub/timestamp_domain.hpp` | 99 | 3 | 4 | 0.89 s |
| `com/pubsub/transport_header.hpp` | 104 | 0 | 4 | 0.91 s |
| `com/event/event_id.hpp` | 86 | 0 | 4 | 0.65 s |
| `com/error_mapping.hpp` | 240 | 3 | 12 | 1.10 s |
| `com/pubsub/publisher.hpp` | 513 | 14 | 11 | 1.05 s |
| `com/event/event_channel.hpp` | 163 | 38 | 5 | 1.18 s |
| reference: `iox2/iceoryx2.hpp` alone | — | — | — | 0.69 s |
| reference: `nlohmann/json.hpp` alone | — | — | — | 0.88 s |

Each row reproduces the proposal's numbers within ±10 % (the proposal recorded
`error_mapping` at 1.17 s and `event_channel` at 1.30 s; repeated runs land at
1.08–1.10 s and 1.18–1.30 s).

Measured closures of the largest transport headers, recorded as the closure
budget (project headers, excluding the header itself, after the migration):

| Header | Closure |
|---|---:|
| `com/event/event_channel.hpp` | 37 |
| `com/event/event_producer.hpp` | 27 |
| `com/pubsub/subscriber.hpp` | 14 |
| `com/pubsub/publisher.hpp` | 13 |
| `com/field/field.hpp` | 11 |

## Decision

The decisions D1–D6 in the change design are adopted:

- **D1 — two declared groups.** `cmake/com-groups.tsv` lists every header under
  `include/nexigen/com/` with its group (`vocabulary` or `transport`).
  `cmake/check_com_dependencies.py` fails when a header is unlisted, when a
  vocabulary header includes `iox2/iceoryx2.hpp` or `nlohmann/json.hpp`
  (directly or through project headers, printing the chain), and when a
  baseline row is stale. `error_mapping.hpp` is transport: its whole surface is
  the mapping of transport error enums, even though it carries no template.
- **D2 — vocabulary JSON moves out of line.** A vocabulary header declares
  `to_json`/`from_json` and includes `<nlohmann/json_fwd.hpp>`; the definition
  lives in `src/com/<area>/<name>.cpp`, together with the free `to_string`
  diagnostics and other non-template bodies. The `std::formatter`
  specializations, the `constexpr` enum helpers (`to_string`/`from_string`, the
  `EnumTraits` tables) and trivial accessors stay inline: they must be visible
  for formatting or constant evaluation and need no parser. The `<format>` header
  they require costs 0.37 s on its own (g++ 15.2.0, best of three), so the
  vocabulary floor is about 0.40 s, not the 0.15 s the first draft assumed;
  removing the parser still removes the `max(json, format)` term.
- **D3 — `EventId` stops constructing the transport value.** The wrapped
  transport identifier was stored only to serve `handle()`, and `handle()` had a
  single consumer in `event.hpp`. The header now stores the numeric tag;
  `event.hpp` builds `iox2::EventId` from `as_value()` at the notification call.
  The header keeps neither the type nor the include; the residual cost is the
  mandated `std::formatter` and its `<format>` floor, not the transport.
- **D4 — compiled units are per area, with one recorded inline exception.**
  `src/com/event/` and `src/com/pubsub/` list their sources explicitly, one file
  per migrated header. The run-scoped service-name helpers (`run_id_from_env`,
  `run_scoped_service`) stay inline: the COM-optional telemetry daemon configs
  call them in header default member initializers, and compiling them would
  force `logging`, `metrics` and `tracing` to link `nexigen::com` when the
  transport is disabled. The com-only `video_stream_service*` helpers are
  compiled.
- **D5 — transport closure is a recorded ceiling.** The largest transport
  headers enter `cmake/header-closure-budget.tsv` at their current closure. The
  point is visibility, not shrinkage.
- **D6 — the docs state the rule, not the numbers.** The architecture rules and
  the quality-gates page describe the vocabulary/transport boundary; this ADR
  holds the measurements.

## Measurements

g++ (Ubuntu 15.2.0-16ubuntu1) 15.2.0, 2026-12-12, `-std=c++23 -fsyntax-only`,
`-DJSON_NOEXCEPTION=1 -D_GNU_SOURCE -D_POSIX_C_SOURCE=200809L -fno-exceptions
-fno-rtti`, best of three, after the migration:

| Translation unit | Before | After |
|---|---:|---:|
| `com/pubsub/error.hpp` | 0.87 s | 0.43 s |
| `com/pubsub/timestamp_domain.hpp` | 0.89 s | 0.42 s |
| `com/pubsub/transport_header.hpp` | 0.91 s | 0.42 s |
| `com/event/event_id.hpp` | 0.65 s | 0.35 s |
| `com/error_mapping.hpp` | 1.10 s | 0.70 s |
| `com/pubsub/safe_id.hpp` | 0.06 s | 0.06 s |
| `com/pubsub/loss_reason.hpp` | 0.85 s | 0.41 s |
| `com/pubsub/publish_outcome.hpp` | 0.89 s | 0.41 s |
| `com/pubsub/wait_outcome.hpp` | 0.85 s | 0.42 s |
| `com/pubsub/callback_progression.hpp` | 0.85 s | 0.41 s |
| `com/pubsub/service_naming.hpp` | 0.81 s | 0.42 s |
| `com/pubsub/publisher.hpp` | 1.05 s | 0.72 s |
| `com/event/event_channel.hpp` | 1.18 s | 0.73 s |
| `com/pubsub/subscriber.hpp` | 1.33 s | 0.72 s |
| `com/field/field.hpp` | 1.26 s | 0.72 s |
| `com/event/event_producer.hpp` | 1.18 s | 0.73 s |
| reference: `iox2/iceoryx2.hpp` alone | — | 0.69 s |
| reference: `nlohmann/json.hpp` alone | — | 0.88 s |
| reference: `<format>` alone | — | 0.37 s |

Two floors decide the results:

- **A vocabulary header now costs the `<format>` standard header**, not the
  parser: the twelve measured vocabulary headers land at 0.35–0.43 s, and the
  pointer-free ones (`safe_id`) at 0.06 s. The mandated `std::formatter`
  specializations keep `<format>` visible, so 0.15 s is not reachable while
  mandate 11 holds. The change is still a 2–2.5× drop and, more importantly,
  vocabulary headers no longer pull `nlohmann` or `iox2` at all.
- **A transport template keeps the transport cost by necessity.** It lands at
  0.70–0.73 s, the `iox2/iceoryx2.hpp` floor, and no longer stacks the parser on
  top: the same headers cost 1.05–1.33 s before because they included the
  JSON-carrying `error.hpp`. This is the expected and accepted shape — the
  template bodies stay inline, the transport stays visible.

`com` header LOC fell from 10 774 to 10 336 after the non-template bodies moved
to `src/com/`. The 9 400 target in the change tasks was below the 9 872
template-line floor and is not reachable without compiling `publisher<T>` and
friends, which would break every user; the measured number is recorded instead.
The JSON baseline (`cmake/com-vocabulary-baseline.tsv`) is empty: header line
plus `ceiling 0`.

The boundary gate is `cmake/check_com_dependencies.py`, wired into
`scripts/run-quality-gates.sh`, CI, and the `nexigen_com_dependencies_gate` /
`nexigen_com_dependencies_gate_selftest` CTest entries. The transport closures
are budgeted in `cmake/header-closure-budget.tsv` and enforced by
`nexigen_header_closure_gate`.

## Consequences

- A consumer that includes a vocabulary header no longer pays for iceoryx2 or
  nlohmann; a consumer that uses `to_json` still does, and links `nexigen::com`
  (it already does).
- The transport templates are untouched and keep their inline bodies.
- A new `com` header needs one row in `cmake/com-groups.tsv`; adding a heavy
  include to a vocabulary header becomes a reviewed edit.
- The `com` suite gained a compiled-surface test: moving the diagnostics and
  JSON pairs out of line made them always-compiled, so the out-of-line
  definitions, hostile-input branches and the `IEventConsumer` default are now
  called directly. The module floor holds (94.5 % line, 80.2 % branch in the
  COM coverage tree).
- No hot-path, allocation, atomic, wire-format or ABI change; JSON is cold path
  by mandate.
