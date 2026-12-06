# Proposal

## Why

`recorder-suite-scoped-capture` put the capture side in place — the recorder subscribes to `Nexigen/<run_id>/<stream>` services, embeds producer-announced schemas, and records per-run — but nothing publishes on those names or announces a schema yet. The log/metric/trace daemons and application sinks still use the hardcoded `Nexigen/Log/nexigen`-style names, and no producer instantiates `com::SchemaPublisher`. So the end-to-end "record everything a run publishes, with schemas" does not fire until the producers adopt the convention.

## What Changes

- **Per-suite service naming.** Producers and daemons derive their telemetry service names from `NEXIGEN_RUN_ID` (`Nexigen/<run_id>/Log`, `Nexigen/<run_id>/Metrics`, `Nexigen/<run_id>/Tracing`, `Nexigen/<run_id>/Events`, `Nexigen/<run_id>/Schema`) instead of hardcoded defaults.
- **Schema publication.** Event producers publish their payload type's schema through `com::SchemaPublisher` (re-announce on an interval), using the codegen'd descriptor from `recorder-schema-codegen`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `com/publish-subscribe`: producers derive per-suite service names and publish their payload schema.

## Impact

- **Code:** log/metric/trace daemon configs and the application sink configs derive service names from the run id; event producers (e.g. `hw/can` `CanPublisher`) own a `com::SchemaPublisher` per payload type.
- **Performance / latency:** none — naming derivation and schema announcement are cold path / low rate.
- **APIs / wire formats:** none (service-name strings change; the descriptor and event payloads are unchanged).

## Dependency

Depends on `recorder-schema-codegen` for the descriptor source; the schema publication uses a hand-written descriptor until codegen lands.
