# Proposal

## Why

The Mull mutation gate is the release bar's strongest signal that the tests
actually catch defects, but its current score is not honest. It counts mutants
in test sources, credits shared `core` headers in every module run, and treats a
timed-out mutant as killed. Measured today, the reported `76.2 / 75.1 / 100.0`
becomes `66.5 / 74.3 / 100.0` when only product code is counted and a timeout is
not credited as a kill. The gate therefore cannot say which module really
improved, and `core` has a 1.5-point margin over its floor, not the apparent 11.

This is the same class of defect as the coverage denominator fixed in
`0010-honest-coverage-baseline`: the instrument, not the code, is producing the
comfortable number. A reproducible serialized run later showed `com` at 50.0,
not 100.0: the parallel run counted test-process failures under contention as
kills.

## What Changes

- **Product-only denominator.** Exclude every file under `tests/` from both the
  mutant count and the score; test code is the instrument, not the subject.
- **Single ownership for shared headers.** Attribute `include/nexigen/core/**`
  mutants to `core` only; other module runs report them as borrowed and keep
  them out of their score. No header is scored twice.
- **Timeouts are not kills.** Report `Killed`, `Survived` and `Timeout`
  separately. The ratchet floor is enforced on the strict score
  (`killed / product_mutants`, timeout not credited); the effective score
  (timeout credited) remains a diagnostic column, never the floor.
- **A self-test for the accounting.** A synthetic Mull Elements report with a
  test-only file, a shared header and a timeout proves the reader applies the
  rules above before it ever sees a real run.
- **Honest baseline, then ratchet up.** Re-baseline the three rows on the
  serialized, repeated measurement. `core` rises to 87.5, `chrono` to 75.8, and
  `com` from a 50.0 pre-test baseline to 74.1 after the targeted com tests; all
  three clear their floors.
- **Targeted survivor tests.** Triage the 169 product survivors by file and
  close the largest clusters (`thread_management`, `json_field`, `shard_pool`,
  `time_sync_monitor`, `domain_map`) with tests that assert behavior, not with
  mutants-specific assertions.
- No production behavior changes; no breaking changes.

## Capabilities

None. This is a measurement and test change with no spec-level behavior change;
`.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Scripts**: `scripts/run-mutation.sh` (scoring and attribution),
  `cmake/check_mutation.py` (strict score, new columns), the synthetic
  self-test.
- **Data**: `quality/mutation.tsv` re-baselined; an optional survivor summary
  (`quality/mutation-survivors.tsv`) names the top files.
- **Docs**: `docs/agents/quality-gates.md` states what the score means and does
  not mean.
- **Tests**: focused additions under `tests/core/` and `tests/chrono/`.
- **Performance / latency / memory**: none in the product. The nightly Mull run
  gets slightly cheaper because test-file mutants are no longer executed.
- **Dependencies**: none added; Mull 18 remains the tool.
