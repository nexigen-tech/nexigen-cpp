# Proposal

## Why

The static quality gates (complexity, naming, result-value, JSON vocabulary,
safety traceability) and the coverage floors already run in CI, but nothing on a
developer machine enforces them before a commit lands. Six consecutive
measurements showed the complexity gate red in `HEAD` while changes were being
archived, and the coverage floors only surface after a full CI round-trip.

The gap is procedural, not analytical: the checks exist and are green, but they
are not wired into the commit path, so a local commit can carry a violation that
CI later rejects.

## What Changes

- Add `.githooks/pre-commit`: clang-format over staged C++ files plus the fast
  full-tree static gates (complexity, naming, result-value, JSON vocabulary,
  safety traceability). Escape hatch: `SKIP_QUALITY_GATES=1`.
- Add `.githooks/pre-push`: the same static gates over the whole tree, so a
  commit made with the escape hatch still cannot be pushed unnoticed.
- Put the shared gate sequence in `scripts/run-quality-gates.sh`.
- Add `scripts/install-git-hooks.sh` to install both through
  `git config core.hooksPath .githooks` (idempotent, checks tool availability).
- Add a `--tier coverage` to `scripts/validate.sh` that configures a coverage
  tree (with the CI fault-injection posture) and runs the gated `coverage`
  target (with the per-module floors already defined in `CMakeLists.txt`).
- Clear the six baseline `record.value()` false positives in
  `tests/metrics/serialization_test.cpp` with the documented `// NX_ALLOW_VALUE`
  opt-out so the result-value gate is green and can run full-tree.
- Mark the programmatic logging worker spec explicit in the app rollback test,
  so the fault-injection coverage run actually exercises the rollback path.
- Document the gates and the install step in `docs/agents/quality-gates.md`.

## Capabilities

None. This is developer tooling and process, with no product behaviour change;
the change opts out of specs (`skip_specs: true`).

## Impact

- New `.githooks/pre-commit`, `.githooks/pre-push`,
  `scripts/run-quality-gates.sh`, `scripts/install-git-hooks.sh`,
  `docs/agents/quality-gates.md`.
- `scripts/validate.sh` gains `--tier coverage` and the real CCN gate.
- `tests/metrics/serialization_test.cpp`: six `// NX_ALLOW_VALUE` annotations.
- `tests/app/telemetry_core_test.cpp`: canonical worker flags set on the
  programmatic logging spec (test-only correction).
- No runtime, API or wire-format changes.
