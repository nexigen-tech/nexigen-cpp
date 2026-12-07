# ADR 0013 — The remaining module floors and their dated targets

- **Status:** Accepted
- **Date:** 2026-12-08
- **Scope:** `quality/ratchet.tsv` (`coverage.module` scopes `canopen`, `hw`, `recorder`, `synchro`)
- **Change:** `openspec/changes/quality-9-5`

## Context

The coverage report already scores `canopen`, `hw`, `recorder` and `synchro`,
but the ratchet had no floor for them: a regression in those modules could not
fail the coverage target. The release bar says no module below 88 % unless a
dated target exists.

Measured on the clean full coverage runs (2026-12-08):

| module | without COM | with COM |
|---|---:|---:|
| canopen | 85.4 | 89.1 |
| hw | 57.5 | 57.2 |
| recorder | 95.1 | 95.2 |
| synchro | — | 95.0 |

## Decision

Add all four to the scored module set and to `quality/ratchet.tsv`:

- `canopen` floor 85.4, target 88.0 by 2027-03-31;
- `hw` floor 57.2, target 88.0 by 2027-03-31 (the hardware-domain code is the
  lowest module; its device paths are exercised mostly by opt-in lab runs);
- `recorder` floor 95.1 (already above 88), target equal to the floor;
- `synchro` floor 95.0 (COM-only scope), target equal to the floor.

The two below-88 modules carry this ADR as their dated record, as
`coverage/definition-of-done` requires. No floor is lowered; every value is the
measured honest baseline.

## Consequences

- A regression in any of the four modules fails the coverage target.
- `canopen` and `hw` have a dated path to 88 %; a future change raises their
  floors with tests and retires this target.
- The module list in `CMakeLists.txt` now matches the report's buckets, so a
  new scored module cannot be added without a ratchet row.
