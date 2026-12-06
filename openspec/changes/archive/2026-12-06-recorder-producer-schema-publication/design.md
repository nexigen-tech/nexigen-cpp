# Design

## Context

The recorder (`recorder-suite-scoped-capture`) subscribes to `Nexigen/<run_id>/<stream>` and embeds producer-announced schemas. Producers and daemons still publish on hardcoded names and never announce a schema, so the capture never fires. This change is the producer-side adoption.

## Goals / Non-Goals

**Goals:**

- Producers and daemons derive service names from `NEXIGEN_RUN_ID`.
- Event producers publish their schema via `com::SchemaPublisher`.

**Non-Goals:**

- No change to the recorder, the descriptor format, or the event payloads.
- The schema descriptor source is codegen (`recorder-schema-codegen`); until it lands, producers use a hand-written descriptor.

## Decisions

### D1 — Derive service names from `NEXIGEN_RUN_ID`

A shared helper (`Nexigen/<run_id>/<stream>` when `NEXIGEN_RUN_ID` is set, the
current default otherwise) replaces the hardcoded strings in the log/metric/
trace daemon configs and the application sink configs. The run id arrives via
the `NEXIGEN_RUN_ID` environment variable already injected by the Execution
Manager.

### D2 — Producers own a `com::SchemaPublisher`

Each event producer instantiates one `com::SchemaPublisher` per payload type
(re-announce on an interval, default 1 s), publishing the codegen'd (or, until
then, hand-written) descriptor on `Nexigen/<run_id>/Schema`.

## Risks / Trade-offs

- **Service-name change is cross-cutting** → Every producer and daemon must
  adopt the helper together, or a run-scoped recorder records nothing. The
  helper is one shared function, and the default (unset run id) preserves
  current behavior, so adoption can land per-module.
- **Schema channel fan-in** → A single per-run schema channel carries every
  type's descriptor; `SchemaPublisher` re-announce keeps the channel bounded.
