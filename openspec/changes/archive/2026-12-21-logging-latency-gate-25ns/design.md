# Design

## Context

Baseline is clean `HEAD 8e118f0d` (2026-12-21): 19 modules, 620 headers
(567 public + 53 detail), 249 `src/` `.cpp`, 20 CLI tools, 198 capabilities,
1 526 requirements, 4 356 scenarios, 71 ADRs, 355 archived changes; no active
changes. All 24 archived changes with `expected-facts.tsv` pass
`--check-change-facts` (normal gate enforces them).

`tests/logging/latency_test.cpp` defines `kAcceptedGateNs = 25.0` and gates
both `medians.accepted <= kAcceptedGateNs` and `metered_ns <= kAcceptedGateNs`
under `NEXIGEN_LOGGING_STRICT_LATENCY && !NX_SANITIZER_BUILD`. The filtered
path ceilings remain `medians.filtered <= 3.0` and
`medians.filtered_p999 <= 2.0`. The prior normative spec
`openspec/specs/logging/log-record/spec.md` (`Hot-path latency budget`)
still says ≤ 20 ns; active docs still say 20 ns; ADR 0061 records the earlier
20 ns gate and the single 20.03 ns flake that led to placement fixes.

## Goals / Non-Goals

**Goals:**

- Record the 25 ns logging gate as an explicit, accepted decision (ADR 0073)
  with reason (host frequency-step noise) and applicability boundary.
- Update `logging/log-record` spec/scenario from 20 ns to 25 ns while
  preserving the requirement and scenario count.
- Synchronize active documentation/comments and CHANGELOG so no active doc
  contradicts the spec/test.
- Keep historical ADR 0061 immutable and keep all other latency gates
  (tracing 20 ns, diagnostics 20 ns, filtered 3 ns/2 ns) unchanged.

**Non-Goals:**

- No production code, test behavior, allocation/latency optimization, or
  threshold change outside logging.
- No retry/quarantine/timeout-inflation mechanism; no change to
  `quality/ratchet.tsv`, coverage exclusions, compile budgets or test-cycle
  budgets.
- No re-litigation of the 20 ns historical target in ADR 0061; no change to
  shared-runner `NEXIGEN_STRICT_LATENCY_TESTS=OFF` policy.

## Decisions

### D1. Adopt 25 ns as the strict logging latency gate

The strict logging gate applies to both accepted enqueue (`medians.accepted`)
and metered+anti-spam accepted path (`metered_ns`) in Release/RelWithDebInfo
builds with `NEXIGEN_STRICT_LATENCY_TESTS=ON` on dedicated hardware. The
boundary is 25 ns instead of 20 ns to absorb host frequency-step noise while
still catching structural latency regressions (a 25 % tolerance, not a
blanket relaxation). The filtered short-circuit ceiling stays median ≤ 3 ns
and p99.9 ≤ 2 ns; zero-allocation and non-blocking guarantees are unchanged.

Applicability boundary: the numeric gate is meaningful only on dedicated
hardware with pinned cores and strict Release flags; shared CI runners keep
`NEXIGEN_STRICT_LATENCY_TESTS=OFF` and run correctness/allocation checks only.
Debug and sanitizer builds keep correctness-only behavior. Other modules'
latency gates (tracing lifecycle 20 ns, diagnostics calibrated 20 ns) are
out of scope and stay unchanged.

### D2. Spec delta for `logging/log-record`

Modify only the existing `Hot-path latency budget` requirement and its
`Release benchmark proves the bound` scenario in
`openspec/changes/logging-latency-gate-25ns/specs/logging/log-record/spec.md`:

- requirement changes `20 ns` → `25 ns` and records the frequency-step-noise
  rationale and dedicated-hardware/`NEXIGEN_STRICT_LATENCY_TESTS` boundary in
  concise prose (≤ 500 characters for the validator);
- scenario changes WHEN to strict Release on dedicated hardware and THEN to
  `≤ 25 ns`;
- keep the `Budget excludes background work` scenario verbatim and all other
  requirements/scenarios untouched.

No requirement or scenario is added/removed; after archive
`requirements 1526` and `scenarios 4356` stay unchanged.

### D3. ADR 0073

Add `docs/adr/0073-logging-latency-gate-25ns.md` (Accepted, 2026-12-21)
recording: context (20→25 ns commit `8e118f0d` without spec/ADR/docs),
decision (25 ns strict logging gate for accepted/metered paths), reason
(host frequency-step noise observed at the 20 ns boundary; ADR 0061 history),
applicability boundary, unchanged guarantees/gates, rejected alternatives
(revert and chase host noise, report-only warning, widen all modules to
25 ns, suppress/retry), consequences and verification. Keep ADR 0061
historical record unchanged.

### D4. Documentation/comment sync

Update all active references to the logging gate:

- `README.md` — hot-path rule and logging unit-test note (25 ns, ADR 0073);
- `docs/articles/logging.md` — hot-path budget text, repeat-suppression
  budget sentence, "what is outside the budget", summary diagram;
- `docs/articles/platform.md` — logging budget sentence (25 ns);
- `docs/project-analysis.md` — latency gate summary and shared-runner note;
- `docs/agents/quality-gates.md` — historical 2026-12-20 sentence clarified
  (then-current 20 ns gate; now 25 ns per ADR 0073);
- `tests/CMakeLists.txt` — logging comment only (`≤25 ns`, ADR 0073; leave
  tracing `≤20 ns` comment unchanged);
- `tests/logging/latency_test.cpp` — comment updated to reference ADR 0073
  and the 25 ns spec gate (code already 25 ns; no behavior change);
- `CHANGELOG.md` — Unreleased `logging-latency-gate-25ns` section.

### D5. Archive and fact handling

After implementation, archive the change, run
`python3 cmake/check_architecture_docs.py --root . --write` twice (second
clean), verify facts: requirements 1526, scenarios 4356 unchanged; ADRs
71 → 72; archived changes 355 → 356. Because the normal gate enforces archived
facts, run `--check-change-facts` on the new archive and on all 24 predecessor
archives with `expected-facts.tsv`; append `adrs: 72` and
`archived_changes: 356` corrections to their `amendment.md` files (and add
references where missing) in the same commit, then verify
`scripts/run-quality-gates.sh` green.

## Verification

- `openspec validate logging-latency-gate-25ns --strict`;
  `openspec validate --archived --strict`.
- `python3 cmake/check_architecture_docs.py --root .` and
  `--check-change-facts` on the new archive plus all 24 predecessor archives.
- `scripts/run-quality-gates.sh`, `check_docs_links.py`,
  `check_vocabulary.py`, `check_complexity.py --threshold 15`,
  `report_test_cycle.py --self-test`.
- Targeted `nexigen_logging_tests` in a configured Release/strict tree if
  available, confirming the existing 25 ns gate behavior is unchanged; no
  production/build/test target changes are introduced.
- Inspect `git diff --name-status` for planned docs/spec/ADR/change files only;
  no production/header/src/tool/CMake target/ratchet/budget edits.
