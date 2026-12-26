# ADR 0108: Coverage debt wave 5 — close archived-change floor debt and raise measured floors

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `coverage-debt-wave5`
- **Specs:** none (`skip_specs: true`; tests, measured floors and records only)
- **Decision:** Close the coverage-floor debt exposed while verifying the archived
  `json-schema-contracts` change with focused behavior tests in existing suites,
  a small compiled helper refactor that removes an unreachable header branch, and
  honest upward-only updates to `quality/ratchet.tsv`. No floor is lowered and
  no coverage exclusion is added. The measured values below become the new
  floors for `coverage.total`, `coverage.module`, `coverage.module.com` and
  `coverage.branch` wherever they rose; the pre-existing higher floors for COM
  `app`/`exec`/`tools` and other modules whose truncated tenth stayed below the
  old floor remain unchanged.
- **Gates:** `coverage.total`, `coverage.module`, `coverage.module.com`,
  `coverage.branch`, `coverage.file`, `quality/ratchet.tsv`,
  `cmake/check_ratchet.py`, `scripts/validate.sh --tier coverage[-com]`.
- **Follows:** ADR 0010, ADR 0057, ADR 0058, ADR 0063, ADR 0094, ADR 0107

## Context

Verification of the archived `json-schema-contracts` change claimed that both
canonical coverage tiers passed, but the working tree still carried
pre-existing per-module coverage debt left by recent production and test work.
The debt was concentrated in COM modules whose test additions had not kept up
with the compiled source set, plus non-COM `exec`/`recorder` paths. No floor
had been lowered; the correct closure was to cover the reachable branches and
then raise measured floors only where the canonical measurements rose.

The verified baseline before this change (fresh sequential coverage runs in the
existing trees) was below the published floors in COM `app` (2377/2479 =
95.9 %, floor 97.5), `tools` (18521/19698 = 94.0 %, floor 94.0), `exec`
(7837/8253 = 95.0 %, floor 95.5), `phm` (1524/1599 = 95.3 %, floor 96.8), `sm`
(1542/1611 = 95.7 %, floor 97.5), and in non-COM `exec` (95.0 %, floor 96.1)
and `recorder` (96.2 %, floor 96.8); the `supervised_entity.hpp` file floor was
also below 100 % because two defensive branches were unreachable.

## Decision

### D1. Close reachable branches with behavior tests

- Add deterministic edge-path tests to existing test translation units:
  `tests/app/application_phase_test.cpp` and
  `tests/app/supervision_channels_test.cpp` for lifecycle reporter failures,
  supervision group-state lookups, trigger conflicts, embedded guard and
  service-name validation; `tests/exec/exec_edge_paths_test.cpp` for exec
  grammar/JSON/validation/telemetry/cgroup helpers;
  `tests/phm/phm_status_snapshot_test.cpp` and
  `tests/phm/phm_observability_test.cpp` for hostile PHM JSON and supervised
  entity group-state edges; `tests/sm/sm_status_snapshot_test.cpp` and
  `tests/sm/sm_observability_test.cpp` for publication, reporter, LSM, state
  manager, manifest and recovery-handler variants; and existing tool/recorder
  suites for observe, metrics-bridge, host-facts, probe-protocol and recorder
  edge paths.
- Keep every test within the 1 500-line test-size budget; no budget ceiling was
  raised. Contract parser truthfulness also fixed `read_bounded_string` to keep
  the previous value on an absent field and removed unreachable `get_ptr` null
  guards in `sm_status_snapshot` and `application_lifecycle_event`.

### D2. Remove the unreachable header branch, not exclude it

`include/nexigen/phm/supervised_entity.hpp` had two defensive branches that no
valid run scope can reach: deriving `SM/Status` through `RunScope::channel` on a
validated scope and re-validating the derived service name. Construct the
documented `prefix + "/SM/Status"` value directly and move listener open plus
name validation to `src/phm/supervised_entity.cpp`; the header now has no
uncovered executable line and satisfies its 100.0 % file floor without an
exclusion. The helper file keeps the same nullopt behavior for an unavailable
SM status field.

### D3. Upward-only measured floors

Canonical sequential runs after the tests and helper refactor measured:

- non-COM: total 31660/32756 = 96.6 % (branch 18687/21673 = 86.2 %); modules
  logged 97.4 %, metrics 96.8 %, app 97.7 %, exec 96.2 %, hub 97.5 %, wire
  95.0 %, hw 100.0 %, recorder 96.9 %, runtime 97.5 %, chrono branch 86.4 %,
  canopen branch 86.4 %, wire branch 82.9 %;
- COM viewer-enabled: total 67750/71016 = 95.3 % (branch 39112/47020 = 83.1 %),
  app 97.5 %, exec 95.5 %, phm 97.1 %, sm 97.7 %, canview 91.0 %, canopen 97.0 %,
  hw 96.4 %, recorder 96.9 %, logging 97.1 %, metrics 97.1 %, tools 94.0 %,
  com branch 87.9 %.

Raise only rows whose truncated measured tenths rose above the existing floor
(see `quality/ratchet.tsv`), with `target = floor`, date `-` and ADR
`0108-coverage-debt-wave5.md`. Rows whose truncated measured value was below an
existing floor (for example COM `app` 97.4 < 97.5, COM `exec` 95.4 < 95.5, COM
`tools` 93.9 < 94.0, COM `canopen` 96.8 < 96.9) keep the existing floor; no row
is lowered, no exclusion is added, and no test is removed or weakened. The
expected-facts record reflects the new `src/phm/supervised_entity.cpp` source
unit (273 -> 274 `source_cpp`) and the new ADR (106 -> 107), with the archive
itself moving 398 -> 399 archived changes.

## Rejected alternatives

- **Lower floors or add exclusions for dead branches.** Both violate the
  ratchet and hide genuine coverage debt; the header branch was refactored
  instead.
- **Claim coverage in ADR 0107 without closing debt.** The archived change
  must describe a verified green tree; this follow-up records the actual
  closure and leaves ADR 0107's verification claims true.
- **Grow a budgeted test file.** Tests were added to small suites or existing
  unbudgeted suites; `cmake/test-size-budget.tsv` ceilings were not raised.
- **Skip the COM viewer aggregate.** `coverage.total com-viewers` is the
  canonical COM scope and remains the measured floor target.

## Verification

- `scripts/validate.sh --tier coverage --j 64` passes non-COM gates with
  31660/32756 = 96.6 % lines and 18687/21673 = 86.2 % branches.
- `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh --tier coverage-com
  --j 64` passes COM gates with 67750/71016 = 95.3 % lines and 39112/47020 =
  83.1 % branches; `include/nexigen/phm/supervised_entity.hpp` is 100.0 %.
- `python3 cmake/check_ratchet.py --root .` and `--self-test` pass; no floor
  decreases; the generated facts and archived `expected-facts.tsv` amendments
  match the final tree.
- Coverage-drift note (fresh canonical verification, 2026-12-26): the fresh
  trees reported non-COM `metrics` 3082/3180 = 96.9 % and COM `metrics`
  3230/3321 = 97.3 %, slightly above the 96.8 % / 97.1 % snapshot figures in
  D3 above. The configured floors 96.8 % / 97.1 % remain met within the
  documented 0.05 tolerance; the fresh totals were 31 660/32 756 (96.7 %
  printed / 96.6 % truncated) non-COM and 67 750/71 016 (95.4 % printed /
  95.3 % truncated) COM.
