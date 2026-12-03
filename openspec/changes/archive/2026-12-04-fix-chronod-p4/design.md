# Design

## Context

See proposal.md for motivation. The publisher's history step and the Kalman's
fixed-point arithmetic are cold paths (10 Hz daemon loop); the goal is
readability and de-duplication with zero behavior change.

## Goals / Non-Goals

**Goals:**

- `publish()` reads as staging -> commit -> history -> state, each a named step.
- The Kalman filter uses one shared fixed-point multiply-shift, not a private copy.

**Non-Goals:**

- No spec-level requirement changes (`skip_specs: true`).
- No change to the fixed-point Q12/Q20 semantics or saturation behavior.

## Decisions

**D1 — Extract `record_history_changes`.** The gap/changed/removed append logic
moves verbatim into a private method invoked between the block commit and the
state update. It reads the previous `last_`/`last_publish_ns_` (updated by the
caller after the call), preserving the publish-before-history ordering from the
earlier change.

**D2 — Shared signed x signed `mul_shift`.** `core::detail::mul_shift_i64_signed`
generalizes `mul_shift_i64` to a signed multiplier (the product sign is the XOR
of the operand signs), using the existing 128-bit `multiply_u64` +
`shift_right_u128`. The Kalman's local `mul_shift` was byte-for-byte identical,
so it is deleted and the call sites use the core helper via a `using` alias.
Alternative: a signed `scale` parameter on `mul_shift_i64` — rejected; the
reverse-map callers pass scales that can exceed `int64`, so a separate function
keeps the unsigned path intact.

## Risks / Trade-offs

- [Large diff, no behavior change] -> covered by the full test matrix.
- [The `using` alias shortens call sites but hides the namespace] -> acceptable;
  the helper is documented in `core::detail`.
