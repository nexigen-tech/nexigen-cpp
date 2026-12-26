# Proposal

## Why

Verification of the archived `json-schema-contracts` change found that the
canonical coverage tiers still failed on pre-existing module debt (COM `app`,
`exec`, `phm`, `sm`, `tools`, `supervised_entity.hpp`, and non-COM
`exec`/`recorder`) even though the archived change claimed the tiers passed.
This follow-up closes the debt in an independent change: behavior tests cover
the reachable branches, one unreachable defensive header branch is removed,
and only floors that rose are raised in `quality/ratchet.tsv`; no floor is
lowered and no exclusion or test removal is used.

## What Changes

- Add deterministic behavior tests in existing suites for application,
  supervision, exec, PHM, SM, observe, metrics-bridge, host-facts,
  probe-protocol, recorder and contract edge paths; fix the contract bounded
  string reader to preserve the previous value when a field is absent.
- Move the `SupervisedEntity` SM-status listener open out of the header into
  `src/phm/supervised_entity.cpp` so `include/nexigen/phm/supervised_entity.hpp`
  is 100 % covered without an exclusion; the helper preserves nullopt behavior.
- Raise upward-only coverage floors in `quality/ratchet.tsv` to the truncated
  measured canonical tenths for every row that rose; retain existing higher
  floors where measured tenths are lower; record ADR 0108.
- Reconcile ADR 0107/CHANGELOG coverage claims with the now-green canonical
  tiers, update quality-gates/overview/README coverage notes, generated facts,
  the quality traceability note, and archive closeout amendments.
- No specification delta (`skip_specs: true`).

## Capabilities

### Modified Capabilities

None; tests, metadata and records only.

## Impact

- **Performance/latency/memory:** none.
- **Tests:** existing suites plus new `src/phm/supervised_entity.cpp` compiled
  helper; no new test target, no budget increase or test removal.
- **Ratchet/docs:** `quality/ratchet.tsv` (upward measured rows),
  `quality/traceability.tsv` coverage note, ADR 0108 + ADR index, ADR 0107 and
  `CHANGELOG.md` reconciliation, coverage docs/overviews, generated facts and
  archive amendments. Post-archive fact corrections are recorded in
  `amendment.md`.
- **Gates:** canonical sequential `scripts/validate.sh --tier coverage --j 64`
  (31660/32756 = 96.6 % lines, 18687/21673 = 86.2 % branches) and
  `NEXIGEN_ICEORYX2_SOURCE_DIR=... scripts/validate.sh --tier coverage-com
  --j 64` (67750/71016 = 95.3 % lines, 39112/47020 = 83.1 % branches),
  `check_ratchet.py`, static gates, OpenSpec archive validation.
