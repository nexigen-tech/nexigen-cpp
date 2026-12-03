# Design

## Context

See proposal.md for motivation. The chrono module's enums (`LockState`,
`TimeDomain`, `SyncMode`, `ServiceFlag`, `ProviderKind`, `TimeDomainClass`) all
use snake_case wire names; `TimeSyncStatus` was the one exception.

## Goals / Non-Goals

**Goals:**

- One wire-name convention across the chrono module.
- A hostile `fd` value cannot be silently truncated.

**Non-Goals:**

- No spec-level requirement changes (`skip_specs: true`).

## Decisions

**D1 — snake_case time-sync vocabulary.** The `EnumTraits` names become `ok`,
`stepped`, `going_backwards`, `rate_exceeded`. The spec references the
PascalCase enumerators (not the wire names) and does not pin the spelling, so no
spec change is required. The single test that asserted `"Stepped"` is updated to
`"stepped"`.

**D2 — Ranged descriptor parse.** `ConsoleSink::from_json` returns unchanged when
the `fd` integer falls outside the `int` range, instead of relying on
implementation-defined narrowing.

## Risks / Trade-offs

- [Wire names change] -> round-trip still holds; no consumer serializes this
  internal enum, and the spelling is not spec-pinned.
