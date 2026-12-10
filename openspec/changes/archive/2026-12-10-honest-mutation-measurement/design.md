# Design

## Context

See `proposal.md` — Why. The current reader in `scripts/run-mutation.sh`
computes `killed = total - survived` over every mutant in the test binary's
Elements report. That binary links the module's product code, its test sources
and the transitive `core` headers, so three different populations end up in one
number.

Measured from the 2026-12-08 reports (`build/mutation/mutation-report/*.json`):

| module | reported | mutants in report | in test sources | owned product mutants | owned strict score | owned effective score | borrowed (core headers) |
|---|---|---:|---:|---:|---:|---:|---:|
| core | 76.2 | 513 | 179 | 334 (222 killed / 71 survived / 41 timeout) | **66.5** | 78.7 | 0 |
| chrono | 75.1 | 506 | 97 | 244 (192 / 47 / 5) | **78.7** | 80.7 | 165 (112 / 51 / 2) |
| com | 100.0 | 481 | 132 | 226 (226 / 0 / 0) | **100.0** | 100.0 | 123 (123 / 0 / 0) |

Two consequences are already visible:

- `chrono` is understated: 165 of its mutants belong to `core` headers, and 51
  of those survive. Its owned score is 78.7, not 75.1.
- `core` is overstated: test sources and timeouts lift 66.5 to 76.2. Its real
  margin over the 65.0 floor is 1.5 points, not 11.

The coverage change `0010-honest-coverage-baseline` set the precedent: fix the
denominator first, then rebase the floor. Here the honest scores remain above
the existing 65.0 floors, so no floor decrease is needed at all.

## Goals / Non-Goals

**Goals:**

- One attributable, reproducible score per module: owned product mutants only.
- A stable TSV schema that names every population instead of hiding it in one
  number.
- An actionable survivor list, so test work targets files rather than modules.
- A scoring self-test that fails if the three distortions return.

**Non-Goals:**

- Do not change production code, test behavior or the nightly schedule.
- Do not add mutation operators, change Mull's configuration or widen the
  module set beyond `core`/`chrono`/`com`.
- Do not lower any floor; do not touch `quality/ratchet.tsv` floors except to
  raise them after tests land.
- Do not bind survivors to specs; this change has no spec delta
  (`skip_specs: true`).

## Decisions

### D1. Product-only denominator

Exclude any path under `tests/` from both numerator and denominator. Test code
is the instrument; mutating it measures the test harness, not the product.

*Alternative considered:* keep test mutants but weight them separately. Rejected:
the report has no reliable test/product split beyond path, and a weighted score
is harder to explain than a clean exclusion.

### D2. Single ownership by path

A mutant belongs to the module whose directory contains the file:

- `include/nexigen/<module>/**` and `src/<module>/**` → that module;
- everything else is **borrowed** and excluded from the owned score, but counted
  in a `borrowed` column for visibility.

`core` therefore owns `thread_management.hpp`, `json_field.hpp`, `shard_pool.hpp`
and the other shared headers. `chrono` no longer pays for `core` survivors.

*Alternative considered:* score borrowed mutants in every run. Rejected: the
same mutant is then counted up to three times and no module can be held
accountable for it.

### D3. Strict and effective scores, floor on strict

Report both:

- **strict** = `killed / owned_product_mutants` — a timeout is not a kill;
- **effective** = `(killed + timeout) / owned_product_mutants` — Mull's
  traditional view, kept as a diagnostic.

The ratchet floor applies to **strict**. A timeout means the suite failed to
finish, which is evidence of *some* detection but not of an assertion; crediting
it hides weak tests. To stop a module gaming strict by hanging everywhere, add a
**timeout cap**: a module above 15% timeouts fails its gate even if the strict
score passes. Current shares: `core` 12.3%, `chrono` 2.0%, `com` 0%.

*Alternative considered:* credit timeout as killed (current behavior). Rejected:
it produced the 76.2 vs 66.5 gap and gives no signal about assertion quality.

### D4. TSV schema v2

`quality/mutation.tsv` becomes eight tab-separated columns:

```text
# module  mutants  killed  survived  timeout  score  borrowed  last_run
core      334      222     71        41       66.5   0         2026-12-08T18:55:33Z
```

`mutants` is owned product mutants; `score` is the strict score;
`borrowed` carries the excluded shared-header count. `cmake/check_mutation.py`
parses v2, rejects inconsistent arithmetic (`killed + survived + timeout ==
mutants`), enforces the 15% timeout cap and keeps its seven-day freshness rule.

### D5. Self-test before the first real run

Add a synthetic Elements JSON fixture with three product mutants (killed,
survived, timeout), one killed test-only mutant, and one killed shared-header
mutant. The reader must report `mutants=3, killed=1, survived=1, timeout=1,
borrowed=1`, `strict=33.3`, `effective=66.7`; it must ignore the test mutant and
keep the shared header out of the owned score. `check_mutation.py --self-test`
covers the TSV rules, including the timeout cap and arithmetic mismatch.

### D6. Floors follow the reproducible baseline

The serialized, two-run measurement is the honest baseline: `core` 87.5,
`chrono` 75.8, and `com` 74.1 after the targeted com tests. The earlier parallel
100.0 was a parallel-contention artifact; the pre-test serialized `com` score
was 50.0. Floors are `core` 85.0, `chrono` 75.0, `com` 65.0, and every module
clears its floor.

*Alternative considered:* immediately set floors to the old parallel baseline.
Rejected: that baseline was not reproducible and overstated `com` by 50 points.

### D7. Survivor triage by cluster, behavior-asserting tests

Work the largest owned clusters first; each new test asserts a contract, not a
mutant:

| module | cluster | survivors |
|---|---|---:|
| core | `thread_management.hpp` | 20 |
| core | `detail/json_field.hpp` | 12 |
| core | `shard_pool.hpp` | 11 |
| core | `settings_io.hpp` | 7 |
| core | `app_id.hpp` | 6 |
| chrono | `time_sync_monitor.cpp` | 15 |
| chrono | `detail/domain_map.hpp` | 8 |
| chrono | `stamp_source.hpp` | 6 |

The optional `quality/mutation-survivors.tsv` records the top files and counts
so the next run can show movement without opening Mull's JSON.

### D8. Cache and concurrency verification

A test edit changes Mull's cache path in the simple case, but a full comparison
found stale reuse across suite changes (a cached `chrono` run killed 13 fewer
mutants than a fresh one). The producer therefore runs each module twice with
`--no-cache` and `--workers 1`, merging statuses conservatively: a kill must
appear in every run, a timeout in every run, and anything mixed survives.
Serialization also removed the parallel-contention false kills that made `com`
look perfect.

## Risks / Trade-offs

- **Timeout policy understates detection** → publish `effective` beside `strict`
  and review timeouts manually; the 15% cap keeps the ambiguity visible.
- **Path-based ownership is coarse** → it is deterministic and documented; a
  header that genuinely serves two modules moves to `core` or gets its own
  module, not a special case.
- **Survivor tests overfit Mull** → require behavior assertions and review the
  test diff; a test that only kills a mutant without asserting a contract is
  rejected.
- **Score jitter from flaky timeouts** → classify a mutant as timeout only after
  a bounded rerun; the cap absorbs the rest.
- **Schema change breaks consumers** → `check_mutation.py`, `release_bar.py` and
  the docs change in the same commit; the self-test runs in the fast gate.

## Migration Plan

1. Land the reader, schema v2, `--self-test` and docs; recompute the three rows
   from the existing reports without rerunning Mull.
2. Re-baseline `quality/mutation.tsv`; confirm the release bar stays green with
   floors at 65.0.
3. Verify cache invalidation on a test edit; fix the nightly invocation if needed.
4. Add survivor tests cluster by cluster; after each batch, raise the floor by
   measurement and record the date.

Rollback: the previous five-column TSV and reader are a single revert; no
product code is involved.
