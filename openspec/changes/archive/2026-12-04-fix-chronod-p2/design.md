# Design

## Context

`nexigen-chronod` is a thin orchestrator over the `nexigen::chrono` library. See
proposal.md for motivation. The daemon must stay allocation-free on its publish
loop and keep its configuration surface to fields the engine actually consumes.

## Goals / Non-Goals

**Goals:**

- Remove dead machinery and duplicated implementations with no behavior change.
- Keep the daemon's cold paths allocation-free and its config honest.

**Non-Goals:**

- No spec-level requirement changes (`skip_specs: true`).
- No split of `publish()`/`main()` and no further dedup (`mul_shift`,
  timespec-to-ns, the 1-ppm predicate) — deferred as separate follow-ups.

## Decisions

**D1 — Drop the `Provider`; call `sample_utc_offset` directly.**
`Provider::utc_offset()` is exactly `sample_utc_offset` with a zero default on
failure, and the daemon never used `prepare`/`acquire`/`snapshot_now`. Replacing
it removes a 64-slot stamper bank that was instantiated and never used.
Alternative: keep the provider "for future use" — rejected; it is dead weight.

**D2 — Use `chrono::read_boot_identity()`.**
The daemon's local `read_boot_uuid` + `boot_token_from_uuid` duplicated the
module's `read_boot_identity` + `boot_token_from_uuid` byte-for-byte. Sharing
the module implementation removes drift risk. The UUID stays a `std::string` so
existing `c_str()` call sites are unchanged.

**D3 — Remove `fit_window`.**
The estimator uses a fixed 64-sample window, not a time window, so the parsed
`fit_window` value never influenced publication. Removing it (and its
parse/validate/serialize/test surface) keeps the config honest.
Alternative: wire `fit_window` into the estimator as a time-based window —
rejected; out of scope and the sample-count window is the chosen design.

## Risks / Trade-offs

- [A config file still carrying `fit_window_ns` is now ignored] -> it already had
  no effect; removal is surface-only.
- [No runtime behavior change] -> verified by the full test matrix and the
  daemon smoke test.
