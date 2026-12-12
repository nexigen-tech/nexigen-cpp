# Proposal

## Why

`nexigen::com` is 71 public headers and 91 % header code: 10 774 header lines against 963 in
`src/`. Measured on 2026-12-12 with the project flags:

| Header | Lines | Includes `nlohmann` | Includes `iox2` | Standalone time |
|---|---:|---|---|---:|
| `com/pubsub/error.hpp` | 149 | yes | no | **0.87 s** |
| `com/pubsub/timestamp_domain.hpp` | 99 | yes | no | 0.91 s |
| `com/pubsub/transport_header.hpp` | 104 | yes | no | 0.94 s |
| `com/event/event_id.hpp` | 86 | no | **yes** | 0.70 s |
| `com/error_mapping.hpp` | 240 | yes | no | 1.17 s |
| `com/pubsub/publisher.hpp` | 513 | yes | yes | 1.12 s |
| `com/event/event_channel.hpp` | 163 | yes | yes | 1.30 s |
| reference: `iox2/iceoryx2.hpp` alone | — | — | — | 0.68 s |
| reference: `nlohmann/json.hpp` alone | — | — | — | 0.85 s |

The costs are almost entirely the two heavy dependencies, not `com` itself. Two problems follow:

1. **Vocabulary headers carry dependencies they do not use.** `com::Error` is an enum with a
   `to_json`; it costs 0.87 s and is included by ~42 files (26 in `com`, 5 `phm`, 3 `sm`,
   3 `synchro`, 2 `app`, 2 `exec`, 1 `contracts`). `com::EventId` costs 0.70 s because it
   includes the whole iceoryx2 header, and it is a two-field struct.
2. **`com` cannot become "compiled" by moving code**, because 62 of its 71 headers are
   template-bearing (9 872 of 10 774 lines): `publisher<T>`, `subscriber<T>`, `field<T>`,
   `event<T>`, `event_consumer_set`, `server<T>` must stay visible. Any proposal that promises
   to compile them is dishonest. What *can* be compiled is the 9 plain headers (902 lines) and
   the non-template definitions embedded in the JSON-carrying vocabulary headers.

So the useful boundary is not "templates to `.cpp`". It is: **vocabulary headers must not drag
the transport or the JSON parser, and their definitions must be compiled; transport templates
keep the transport dependency by necessity.**

## What Changes

- **Vocabulary headers become dependency-light.** `com/pubsub/error.hpp`,
  `timestamp_domain.hpp`, `transport_header.hpp`, `event/event_time.hpp`, `publish_outcome.hpp`,
  `loss_reason.hpp`, `safe_id.hpp`, `service_naming.hpp` (the 22 JSON-carrying headers that are
  not template-based) stop including `nlohmann/json.hpp` and `iox2/iceoryx2.hpp`. Their
  `to_json`/`from_json`/`to_string` definitions move to compiled units under `src/com/`;
  declarations use `<nlohmann/json_fwd.hpp>`. `com/event/event_id.hpp` drops its iceoryx2
  include: the header stores the numeric tag and the transport value is built at the
  notification call in `event.hpp`.
- **The 9 plain headers are compiled.** Their non-template bodies move to `src/com/`,
  leaving declarations (this is the "compiled units" half, and it is small on purpose).
- **A boundary check is added:** a `com` header that includes `iox2/iceoryx2.hpp` must be in
  the transport group (publisher, subscriber, event, field, client, server, node, waitset,
  e2e, video transport); a header in the vocabulary group must not. The group is a file list,
  like the JSON-free list, and the gate reports a chain when it is violated.
- **Closure budget:** the transport headers keep a recorded closure ceiling (their cost is the
  transport and cannot shrink much); the vocabulary headers are kept light by the dependency
  gate instead of a closure row.
- Record the before/after and the boundary rule in an ADR, and update the architecture rules:
  a transport template may depend on the transport; a vocabulary type may not.

Non-goals: compiling the transport templates (they cannot be), replacing iceoryx2, changing
`com` semantics or wire formats, and touching `contracts` payloads (already JSON-carrying by
mandate; their out-of-line split is a separate decision).

## Capabilities

### New Capabilities

- `com/compiled-units`: the vocabulary/transport split inside `com`, which headers are compiled
  versus template-only, the dependency rule for each group, and the closure budget that keeps
  the transport cost where it belongs.

### Modified Capabilities

None. `quality/module-layering` and `quality/public-surface` are unchanged; `com` stays one
module and one rank.

## Impact

- **Performance / latency / memory:** none. Vocabulary JSON/format definitions move between
  translation units; no hot-path code changes, no allocation or atomic changes. The transport
  templates and their inline paths are untouched.
- **Compile time (measured baseline):** `pubsub/error.hpp` 0.87 → ≤ 0.45 s (about 42 includers),
  `timestamp_domain` 0.91 → ≤ 0.45, `transport_header` 0.94 → ≤ 0.45, `event_id` 0.70 → ≤ 0.45.
  The residual is the `<format>` standard header (0.37 s alone), which the mandated
  `std::formatter` keeps visible. `publisher`/`event_channel` drop from ~1.1–1.2 s to
  0.72–0.73 s because the transport headers no longer stack the parser; the residual is the
  iceoryx2 floor. Expected full-build saving ≈ 15–25 s single-core.
- **Observability:** none.
- **APIs / package:** no serialization/format signature changes; the headers keep their names
  and namespaces. `EventId::handle()` (module-internal surface) is removed and the `safe_id`
  helpers are no longer `constexpr`, because those bodies are compiled. A consumer that used
  `to_json` still does — the definition is now in the library archive, so a program must link
  `nexigen::com` (it already does).
- **Code:** 22 vocabulary headers, 9 plain headers, new `src/com/**/*.cpp` units,
  `src/com/CMakeLists.txt`, a new gate
  (`cmake/check_com_dependencies.py` or an extension of `check_json_free.py`),
  `cmake/header-closure-budget.tsv`.
- **Docs:** ADR, `docs/agents/architecture-rules.md` (vocabulary vs transport dependency
  rule), `docs/agents/quality-gates.md`, GLOSSARY.
