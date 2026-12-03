# Design

## Context

See proposal.md for motivation. The daemon's fixed-cadence loop and the domain
change-detection predicate are cold paths; the goals are testability and
de-duplication with zero behavior change.

## Goals / Non-Goals

**Goals:**

- The backlog-skip deadline math is a pure, unit-tested function.
- The 1-ppm scale change check lives in one place.

**Non-Goals:**

- No spec-level requirement changes (`skip_specs: true`).
- No change to the 1-ppm threshold semantics (the division form is exactly
  equivalent to the previous product form).

## Decisions

**D1 — Extract the deadline arithmetic.** `detail/deadline.hpp` holds
`deadline_less`, `add_interval`, and `next_deadline` (which returns
`now + interval` when the advanced deadline has already passed). `run_loop`
reads the clock and calls `next_deadline` per tick; the arithmetic itself has no
syscall, so `test_deadline_arithmetic` drives it deterministically.

**D2 — Shared 1-ppm predicate.** `detail::scale_moved_ppm(candidate, published)`
replaces the two inline comparisons. It uses `difference > published / 1e6`,
which is exactly `difference * 1e6 > published` but cannot overflow a 64-bit
product, and drops the unsigned `scale_difference` helper that only
`row_changed` used.

## Risks / Trade-offs

- [Behavior must be unchanged] -> verified by the full test matrix; the
  equivalence of the two 1-ppm forms is proven by integer-division identities.
- [New header adds a dependency edge] -> header-only, no link change.
