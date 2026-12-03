# Design

## Context

Two tracing config types parse JSON with a "fresh default + replace" shape:

```cpp
TraceDaemonConfig parsed{};   // Iceoryx2TraceSinkConfig parsed{};  likewise
core::detail::read_string(j, "service_name", parsed.service_name);
...
out = std::move(parsed);
```

Because `parsed` starts from the struct's default member initializers, any field
absent from a valid JSON object is reset to its default instead of preserving
the destination's prior value — contradicting the headers' documented
"missing or wrongly typed fields keep their prior value" contract. The sibling
configs already do it correctly, field-by-field:

- `TracerProviderConfig::from_json` (`src/tracing/record_format.cpp`) — writes
  directly into `out.worker_thread` / `out.max_tracers` / etc.
- `JsonFileTraceSinkConfig::from_json` (`src/tracing/sink_format.cpp`) — writes
  directly into `out.path` / `out.rotation` / etc.

This is a cold, initialization-time path: no span, sink `on_event`, or consumer
drain code is involved, and no concurrency or atomics are in play (the design
rules about `alignas(64)`, shard sizing, and `std::memory_order` do not apply to
this change).

## Goals / Non-Goals

**Goals:**

- Make `TraceDaemonConfig::from_json` and `Iceoryx2TraceSinkConfig::from_json`
  preserve prior values for missing or wrongly typed fields, matching the other
  tracing configs and the documented contract.
- Capture that contract in the two capability specs so it is regression-tested.

**Non-Goals:**

- No change to validation rules, `to_string`/`std::formatter`, or
  `to_json` output for either config.
- No change to the settings loader (`tracing_settings.cpp`), which already
  merges through `core::settings_io` with its own diagnostic model.
- No change to any `SpanRecord`/`SpanFrame`/`SpanAttribute` layout or any other
  module.

## Decisions

### D1 — Field-by-field update on `out`, drop the staging default

Rewrite both `from_json` bodies to call `core::detail::read_*` directly on
`out`, removing the `parsed{}` local and the trailing `out = std::move(parsed)`.

- **Rationale**: this is exactly the pattern the two correct sibling configs
  use, and it is what makes "missing field keeps prior value" hold — the read
  helper only mutates the field when the key is present and typed correctly.
- **Alternatives considered**: keep `parsed{}` but copy `out` into it first
  (`TraceDaemonConfig parsed = out;`) — rejected: it adds a full struct copy for
  no benefit over reading into `out` directly.

### D2 — `app_id` is assigned only on a valid, present value

For `Iceoryx2TraceSinkConfig::from_json`, replace the current
`read_string(...)` + `AppId::create` + `else AppId{}` block with:

```cpp
std::string app_text;
if (core::detail::read_string(j, "app_id", app_text)) {
    if (auto id = core::AppId::create(app_text); id) {
        out.app_id = *id;
    }
    // an invalid app_id keeps the prior value (no else branch)
}
```

- **Rationale**: an absent `app_id` keeps the prior value (including the
  default `"TRCE"`), and a present-but-malformed `app_id` also keeps the prior
  value instead of resetting to an empty `AppId`, matching the new requirement.
- **Alternatives considered**: keep resetting an invalid `app_id` to empty —
  rejected: that is the "reset on bad input" behavior being removed.

## Risks / Trade-offs

- **[Behavior change on partial JSON]** A caller that parsed a partial JSON into
  a config with non-default values previously got defaults back for the missing
  fields; now it keeps the prior values. → This is the documented contract; the
  new scenarios pin it. No consumer is expected to depend on the old reset
  behavior.
- **[`app_id` default masks an invalid value]** With D2, a malformed `app_id`
  silently keeps `"TRCE"` (or whatever prior value), so an operator typo is not
  surfaced here. → Validation and the settings loader (which does emit
  diagnostics) remain the place where a bad `app_id` is reported; this change
  only governs the raw `from_json` deserialization contract.

## Migration Plan

None required — this is a cold-path deserialization correctness fix with no data,
format, or ABI change. Rollback is a revert of the change. The affected specs are
updated in place through their delta files at archive time.

## Open Questions

None.
