# Design

## Context

See `proposal.md`. The build-budget row format is
`metric<TAB>ceiling<TAB>target<TAB>target_date`. `cmake/check_build_budget.py` treats the
second column as a shrink-only ceiling and the third as a dated upper-bound target:

```python
if value > ceiling + 1e-9:                       # fail now
elif value < ceiling - tolerance:                # fail: lower the ceiling in this change
if date != "-" and date < today and value > target + 1e-9:   # fail: missed the target
```

For `json_reach_share` the measured value is 59 / 570 = **10.35 %**, the ceiling is **10.4**,
the target is **10.9**, and the tolerance is `1e-9`. So the row passes on both counts: the
ceiling is the rounded measurement, and 10.35 ≤ 10.9 means the dated target is met. The gate is
right; only the written rationale is wrong.

## Goals / Non-Goals

**Goals:**

- One date disappears because there is no work left behind it.
- Every place that repeats the wrong rationale says the true thing.
- The change is auditable: the diff is four files and its verification includes a negative
  test that the ceiling still bites.

**Non-Goals:**

- No change to `check_build_budget.py` or its tolerance: the classification logic was correct.
- No re-scoring of the archived `close-hygiene` artifacts (they are a historical record).
- No parser work; the optional programme in `TODO.md` stays optional.

## Decisions

1. **Drop the date, keep both numbers.** `json_reach_share 10.4 10.9 -` preserves the ceiling
   (10.4 %, shrink-only) and leaves the achieved 10.9 % visible as the target it met. Deleting
   the target too would erase what the row was for; rewriting it to 10.4 would conflate ceiling
   and target, which every other row keeps distinct.

2. **Do not lower the ceiling.** The measured share is 10.3509 %; the recorded 10.4 is the
   one-decimal form the report prints, and `check_build_budget.py` uses `1e-9` tolerance for
   this row. A ceiling of 10.3 would fail on a clean tree. Lowering the ceiling is a separate
   act and would need the exact measured fraction, not the rounded display.

3. **Fix the documents in the same change.** The wrong sentence exists in `CHANGELOG.md`,
   `docs/agents/quality-gates.md` and `TODO.md`; leaving any of them would re-create exactly the
   class of drift this change removes. `docs/adr/0032-json-out-of-line-modules.md` keeps its
   "12.6 % by 2028-06-30" text: it records the projection of that decision at that time.

4. **The self-test already covers the rule.** `check_build_budget.py --self-test` exercises the
   ceiling, shrink-only and dated-target branches with synthetic rows; no new test is needed for
   a documentation correction. The verification instead proves the live row still enforces:
   a temporary ceiling of 10.3 must fail, and a date far in the past must pass.

## Risks

- **`-` in the date column is mistaken for "no enforcement".** Mitigation: the ceiling is the
  enforcement, and the proposal/design state it; `json_direct_carriers` already carries `-` with
  its 17/17 ceiling, so the shape is established.
- **A future wave adds a parser carrier and the target silently disappears.** Mitigation: the
  ceiling at 10.4 % fails first, which is stricter than the removed 10.9 % target.
- **Someone edits the archived `close-hygiene` files later.** Mitigation: the `CHANGELOG.md`
  correction names the earlier rationale as wrong, so the record stays consistent without
  rewriting history.

## Verification

- `python3 cmake/check_build_budget.py --root .` prints `json reach 10.4% (59 of 570 headers)`
  and exits 0.
- `python3 cmake/check_build_budget.py --root . --self-test` passes.
- A temporary copy with ceiling `10.5` fails with "is below the recorded ceiling"
  (shrink-only), and one with ceiling `10.3` fails with "exceeds the recorded
  ceiling"; a temporary copy with date `2027-01-01` passes.
- `python3 cmake/check_ratchet.py --root .` still accepts 50 gates.
- `grep -rn '2028-06-30' quality/ docs/agents/ docs/adr/ TODO.md CHANGELOG.md` returns only
  two historical records: the ADR 0032 post-wave-1 projection and the wave-1 changelog entry.
- `openspec validate close-json-reach-target` is valid.
