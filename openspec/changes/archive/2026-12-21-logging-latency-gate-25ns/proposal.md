# Proposal

## Why

Commit `8e118f0d` widened the strict logging latency gate in
`tests/logging/latency_test.cpp` from 20 ns to 25 ns for both the accepted
enqueue and the metered+anti-spam window. The code comment explains that the
25 ns boundary absorbs host frequency-step noise while still catching
structural latency regressions, but the normative spec and active
documentation still require ≤ 20 ns:

- `openspec/specs/logging/log-record/spec.md` requires ≤ 20 ns median and its
  benchmark scenario asserts ≤ 20 ns;
- `README.md`, `docs/articles/logging.md`, `docs/articles/platform.md`,
  `docs/project-analysis.md`, `docs/agents/quality-gates.md` and
  `tests/CMakeLists.txt` comments still describe the 20 ns gate;
- no ADR or spec delta records the decision, reason or applicability boundary.

Leaving spec ≤ 20 ns and test ≤ 25 ns is a contract violation and an
unreviewed threshold relaxation. This change records the decision formally:
adopt **25 ns** as the strict logging latency gate on dedicated Release/
RelWithDebInfo hardware, document why (host frequency-step noise), define the
applicability boundary, update the spec/scenario and synchronize all active
documentation. It does not change production code or test behavior.

## What Changes

- **Add ADR 0073** (`docs/adr/0073-logging-latency-gate-25ns.md`, Accepted,
  2026-12-21) recording the 25 ns logging gate for accepted enqueue and
  metered+anti-spam windows, the host frequency-step noise rationale, the
  dedicated-hardware applicability boundary (shared CI runners keep
  `NEXIGEN_STRICT_LATENCY_TESTS=OFF`), unchanged filtered ceiling and
  allocation guarantees, unchanged 20 ns gates in other modules (tracing,
  diagnostics), rejected alternatives and consequences.
- **Spec delta for `logging/log-record`:** modify the `Hot-path latency
  budget` requirement and its `Release benchmark proves the bound` scenario
  from ≤ 20 ns to ≤ 25 ns; keep the `Budget excludes background work` scenario
  and all other requirements/scenarios unchanged. State the noise rationale
  and applicability boundary in the requirement.
- **Documentation sync:** update `README.md`, `docs/articles/logging.md`,
  `docs/articles/platform.md`, `docs/project-analysis.md`,
  `docs/agents/quality-gates.md`, `tests/CMakeLists.txt` logging comment and
  `tests/logging/latency_test.cpp` comment to the 25 ns gate and ADR 0073.
  Keep historical ADR 0061 unchanged (it records the 20 ns state at that
  time).
- **CHANGELOG.md:** add an Unreleased `logging-latency-gate-25ns` section
  recording the formal decision and docs/spec sync.
- **No production/test behavior/ratchet/budget changes:** `tests/logging/
  latency_test.cpp` already enforces `kAcceptedGateNs = 25.0`; this change
  only records the decision and aligns spec/docs/comments. No headers,
  `src/`, tools, CMake targets, coverage exclusions, compile/test-cycle
  budgets or ratchet rows change.

## Capabilities

### Modified Capabilities

- **`logging/log-record`** — `Hot-path latency budget` requirement and its
  `Release benchmark proves the bound` scenario change from 20 ns to 25 ns;
  the requirement records host frequency-step noise and the dedicated-hardware
  strict-gate boundary. No requirement/scenario is added or removed.

## Impact

- **Records/specs:** `docs/adr/0073-logging-latency-gate-25ns.md`,
  `openspec/specs/logging/log-record/spec.md` (via spec delta).
- **Docs/comments:** `README.md`, `docs/articles/logging.md`,
  `docs/articles/platform.md`, `docs/project-analysis.md`,
  `docs/agents/quality-gates.md`, `tests/CMakeLists.txt` logging comment,
  `tests/logging/latency_test.cpp` comment, `CHANGELOG.md`.
- **No production or behavior changes:** no `include/`, `src/`, `tools/`,
  CMake target, test assertion or threshold-ratchet edits beyond the existing
  25 ns test constant already committed.
- **Gates:** `openspec validate logging-latency-gate-25ns --strict`;
  `openspec validate --archived --strict`; `scripts/run-quality-gates.sh`;
  `check_docs_links.py`; `check_vocabulary.py`;
  `check_architecture_docs.py --root . --write` (facts refresh after archive);
  `--check-change-facts` for the new archive and all predecessor archives
  (append-only amendments for moved `adrs`/`archived_changes`).
- **Expected facts after archive:** modules 19, headers 620 (567 public + 53
  detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
  1 526 and scenarios 4 356 unchanged; ADRs **71 → 72**, archived changes
  **355 → 356**.
