# Proposal

## Why

`close-hygiene` raised the aggregate coverage floor to 95.0 and the trees now measure 95.6 %
(non-COM) and 95.0 % (COM). The module and branch floors were left at their pre-gain levels, so
most of the gain is not ratcheted: a module can lose two to five points without failing.

| Row | Floor | Measured | Slack |
|---|---:|---:|---:|
| `coverage.module logging` | 91.7 | 96.5 | 4.8 |
| `coverage.module exec` | 93.3 | 96.2 | 2.9 |
| `coverage.module canopen` | 95.0 | 96.9 | 1.9 |
| `coverage.module hub` | 95.9 | 97.1 | 1.2 |
| `coverage.module recorder` | 96.1 | 96.9 | 0.8 |
| `coverage.module metrics` | 95.8 | 96.4 | 0.6 |
| `coverage.module chrono` | 96.3 | 96.5 | 0.2 |
| `coverage.branch core` | 88.5 | 89.0 | 0.5 |
| `coverage.module.com tracing` | 96.0 | 96.9 | 0.9 |
| `coverage.module.com app` | 93.8 | 94.8 | 1.0 |

The aggregate floor catches a tree-wide regression but not a local one: dropping `exec` from
96.2 to 93.3 while another module rises would still pass the aggregate.

## What Changes

- **Raise every `coverage.module`, `coverage.module.com` and `coverage.branch` floor to the
  measured value**, following one rule: a floor is raised to the **minimum measured value across
  the trees that enforce it**, never to the best one. `coverage.module` rows are enforced in both
  trees unless a `coverage.module.com` row overrides them for the COM tree, and `tools` is the
  concrete case: 93.4 % non-COM, 91.4 % COM, so its floor rises 91.1 → 91.4, not to 93.4.
- **Collapse an achieved target when the new floor passes it.** Where the old target is below the
  new floor (for example `logging` target 94.0, `exec` target 93.3), set target = floor and clear
  the date; where the target is a genuine future goal above the floor (`tools` 94.0, `com` 97.0,
  `hw` 88.0, `tools-hw` 88.0, `coverage.branch com` 85.0, `coverage.module.com app` 96.7,
  `coverage.module.com hw` 88.0), keep it and its date.
- **Keep the `adr` column unchanged.** Raising a floor needs no escape hatch; only a decrease
  does.
- **Leave the viewer rows alone** (`canview`, `logview`, `videoview`): they are scored by the
  `viewers` tier, which this change does not run.

Non-goals: changing any test, exclusion or aggregate floor; closing the remaining dated coverage
targets (`tools` 94.0, `com` 97.0, `app` 96.7 in COM, branch `com` 85.0, hardware buckets).

## Capabilities

None. The coverage spec already requires floors to come from the single ratchet file and to rise
with the measured value; no scenario changes. `.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Files:** `quality/ratchet.tsv` (module, module.com and branch rows), `CHANGELOG.md`.
- **Gates:** `cmake/check_ratchet.py` must accept the rise; `scripts/validate.sh --tier coverage`
  and `--tier coverage-com` must both pass with the raised floors.
- **Risk:** a floor above what one tree measures fails that tree. The minimum-over-trees rule is
  the mitigation, and both tiers are re-run in the change.
- **Code / behaviour / APIs:** none.
