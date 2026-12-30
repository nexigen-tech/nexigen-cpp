# ADR 0137: Release-bar evidence calibration

- **Status:** Accepted
- **Date:** 2026-12-30
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0060, ADR 0078, ADR 0079, ADR 0136

## Context

`quality/release-bar.tsv` carried the 2026-12-16 report with
`header-cost PASS 30 header(s): median 475 ms, p95 4078 ms`, while the
2026-12-30 `quality/header-cost.tsv` evidence measures the current 48-header
sample (`cmake/header-cost-sample.txt` names 48 headers; max median
3 167.9 ms, max p95/max 3 203.5 ms, worst spread 23.8 %). The stale report
was not current evidence, `docs/agents/quality-gates.md` said so explicitly,
and `TODO.md` kept the refresh as an open item. Nothing prevented a future
sample change from leaving the tracked release-bar evidence stale again.

`cmake/release_bar.py` emits `# gate<TAB>verdict<TAB>detail` for twelve gates
in fixed `gates()` order. CI runs `--skip-heavy` without a configured build
tree (so `header-cost` may SKIP there), while curated repository evidence runs
against a configured `build-release-com` tree so `header-cost` measures the
live sample. `README`-style record gates and `quality/header-cost` calibration
were compiler-free; extending that existing calibration test keeps one owner.

## Decision

### D1 — Refresh the tracked report with the existing aggregate runner

Run on current `HEAD` with a configured and built `build-release-com` tree:

```sh
python3 cmake/release_bar.py --root . --skip-heavy
```

The command keeps the twelve canonical gates in `gates()` order
(`coverage`, `measurement`, `flake`, `static-depth`, `fuzzing`, `mutation`,
`latency`, `traceability`, `safety`, `maintainability`, `header-cost`,
`supply-chain`) and unchanged thresholds/verdict semantics. Remove the
git-ignore entry so `quality/release-bar.tsv` is tracked as point-in-time
evidence instead of a local-only ignored artifact. The refreshed 2026-12-30
run has 8 PASS, 0 FAIL and 4 SKIP rows (coverage, fuzzing, mutation and
latency are absent nightly/heavy artifacts on this host) and the live row
`header-cost PASS 48 header(s): median 472 ms, p95 2898 ms, worst spread
19.2% on sm/sm_manifest.hpp (135.4s)`; values stay below the 5 000 ms hard
bound. Record the measured values verbatim; do not normalize or hand-edit
timings. CI workflow semantics are unchanged.

### D2 — Compiler-free release-bar calibration guard

Extend `tests/quality/measurement_calibration_test.py` (existing
`nexigen_measurement_calibration_test` in both Python CTest branches, existing
three `@scenario quality/header-cost#...` annotations, <=500 lines) with pure
helpers that load `cmake/release_bar.py` by path and derive the canonical gate
names from `gates(root, True)` without invoking subprocesses. The guard
validates `quality/release-bar.tsv`:

- header is exactly `# gate<TAB>verdict<TAB>detail`;
- every data row has exactly three tab-separated fields;
- gate names equal the canonical twelve gates in order (missing, extra,
  duplicate or reordered gates fail closed);
- every verdict is `PASS` or `SKIP` (no `FAIL`);
- exactly one `header-cost` row is `PASS` and its detail matches
  `<N> header(s): median <x> ms, p95 <y> ms, worst spread <z>% on <header>`
  (with optional trailing elapsed seconds), with finite non-negative numeric
  fields;
- `N` equals the current data-row count of `cmake/header-cost-sample.txt`
  (currently 48).

Fixtures in the existing test method prove the committed report passes and
that the stale 30-header report (naming the expected sample count), a
missing/extra/duplicate/reordered gate, malformed rows, a FAIL verdict, a
wrong sample count and malformed `header-cost` detail all fail. The guard
never asserts timing magnitudes, spread thresholds, elapsed seconds or the
worst-spread header identity against the report.

### D3 — Spec, ADR and active-record synchronization

Keep the `quality/header-cost` requirement and three-scenario/count contract,
update its delta/main text for the release-bar report guard, add this ADR and
its index entry, and synchronize `docs/agents/quality-gates.md`, `TODO.md`,
`tests/quality/quick_architecture_hygiene_test.py`,
`quality/traceability-risk.tsv`, `quality/traceability.tsv`, `AGENTS.md`,
`openspec/config.yaml` and `CHANGELOG.md`. Add runtime allowlist rows for the
nightly mutation artifacts so the docs-links gate stays valid on a clean
checkout where those ignored files are absent. No capability, requirement,
scenario, runtime code, threshold, protocol or public surface changes.

## Rejected alternatives

- **Leave the stale 2026-12-16 report** — rejected: it hides the 30 → 48
  sample drift, contradicts the 2026-12-30 `quality/header-cost.tsv` evidence
  and keeps the TODO item open.
- **Commit a SKIP-only CI-style artifact** — rejected: it would not contain
  the live `header-cost` evidence required by the refresh item.
- **Gate exact timing values, elapsed times, spread or host-specific
  measurements** — rejected: runners vary by more than the improvements chased
  (ADR 0060); timing stays corroborating evidence only.
- **Add a separate release-bar evidence gate/CTest** — rejected: overkill for
  one report schema and would duplicate the compiler-free calibration test;
  extending the existing test keeps one owner and no new CTest name.

## Verification

Acceptance requires: sequential targeted checks
(`tests/quality/measurement_calibration_test.py`,
`cmake/release_bar.py --self-test`,
`tests/quality/quick_architecture_hygiene_test.py`,
`tests/quality/documentation_integrity_test.py`,
`tests/quality/quality_gates_docs_gate_test.py`,
`tests/quality/spec_consistency_test.py`, docs/architecture/ratchet/scenario
gates and strict OpenSpec validations), `scripts/run-quality-gates.sh`, and
the canonical eight-cell `scripts/run-test-matrix.sh -j 64` sequential
Debug/Release/TSan/ASan × COM/COM-free matrix. No `include/` header, source,
target, budget, schema or floor changes, so Doxygen and coverage evidence stay
unchanged. Final facts are `18/534/480/54/276/22/249/1913/5880/136/428`;
archive closeout uses
`python3 cmake/record_archive_fact_corrections.py --root . --write --successor
refresh-release-bar-evidence --date 2026-12-30` to append 96 final snapshots
(1 084 → 1 180 ledger data rows, zero preflight), followed by
`graphify update .` and clean committed tree verification.
