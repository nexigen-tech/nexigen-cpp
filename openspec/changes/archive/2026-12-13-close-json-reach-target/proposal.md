# Proposal

## Why

`close-hygiene` kept the 2028-06-30 date on `json_reach_share` with a written reason that the
gate would fail if the date were pulled in. That reason is wrong. The metric is
lower-is-better, and the row already reads `json_reach_share  10.4  10.9  2028-06-30`:
the ceiling is **10.4 %** and the dated target is **10.9 %**, measured at 10.4 % (59 of 570
public headers). The target is met, so the date has no work left to govern.

The error is not cosmetic. It is recorded in four places that now teach the wrong rule:

- `quality/build-budget.tsv` — a three-line comment claiming the date cannot move.
- `CHANGELOG.md` — the `close-hygiene` bullet repeats the claim.
- `docs/agents/quality-gates.md` — "target 10.9 % by 2028-06-30" for both JSON rows.
- `TODO.md` — "Parser program closed with a dated deferral" presents a met target as deferred.

Proof that the date is free to move:

```
$ sed 's/2028-06-30/2027-01-01/' quality/build-budget.tsv > /tmp/bb.tsv
$ python3 cmake/check_build_budget.py --root . --budget /tmp/bb.tsv --today 2026-12-13
budget: ... json reach 10.4% (59 of 570 headers) ...      exit=0
```

## What Changes

- **`quality/build-budget.tsv`**: set the `json_reach_share` date to `-` and delete the
  incorrect comment block. The ceiling stays **10.4** and the target stays **10.9**; the row
  keeps its shrink-only enforcement, which is already stricter than the dated target it used
  to carry.
- **`CHANGELOG.md`**: rewrite the `close-hygiene` "One baseline horizon" bullet so both JSON
  rows drop their dates because both targets are met (17/17 and 10.4 % ≤ 10.9 %), and note
  that the earlier deferral reason was a misreading of the metric direction.
- **`docs/agents/quality-gates.md`**: state the measured values and the met targets without a
  date for both JSON rows.
- **`TODO.md`**: replace "closed with a dated deferral" with the measured fact — the pair
  program's 10.9 % target is met at 10.4 %, the optional parser work stays optional.

Non-goals: lowering the 10.4 % ceiling (it is already the measured value and the row is
shrink-only), touching the 2028-06-30 rows inside archived changes (they are history), and
reopening the optional parser programme.

## Capabilities

None. The `quality/header-cost` spec already allows `-` for a target date and requires only
that the row fail above its ceiling, below its ceiling until the ceiling is lowered, and after
its target date *while above the target* — none of which changes. `.openspec.yaml` sets
`skip_specs: true`.

## Impact

- **Files:** `quality/build-budget.tsv`, `CHANGELOG.md`, `docs/agents/quality-gates.md`,
  `TODO.md`. No code, test or build change.
- **Gates:** `check_build_budget.py` and `check_ratchet.py` must stay green; the shrink-only
  rule and the ceiling are untouched.
- **Performance / latency / memory / APIs:** none.
