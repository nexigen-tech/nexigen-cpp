# Design

## Context

The gates exist and are green, but they only run in CI. A local commit can carry
a violation that is discovered one CI round-trip later, and the coverage floors
are only exercised by the CI job.

## Decisions

### Hooks call one shared runner

`.githooks/pre-commit` and `.githooks/pre-push` are thin wrappers around
`scripts/run-quality-gates.sh`. Pre-commit passes `--format-staged`; pre-push
runs the same gates with no formatter and no build. A single runner means the
hook, the validation ladder and CI cannot drift apart silently.

### `core.hooksPath`, not copied files

`scripts/install-git-hooks.sh` points the repository at `.githooks/`. Hook
updates take effect immediately and nothing is written into `.git/hooks`.

### Bypass is explicit and rechecked

`SKIP_QUALITY_GATES=1` skips either stage, but the pre-push hook re-runs the
gates over the whole tree, so an emergency commit cannot be pushed without the
checks unless the variable is set again.

### Coverage is a separate ladder tier

`scripts/validate.sh --tier coverage` configures a dedicated tree with
`NEXIGEN_ENABLE_COVERAGE=ON` and fault injection (the CI posture), builds it and
runs the gated `coverage` target. The per-module `--module-fail-under` floors
already live in `CMakeLists.txt`; the tier only exposes them locally.

### Baseline cleared, not baseline-filtered

`check_result_value.py` previously reported six `.value()` false positives in a
metrics test. They are `std::variant::value()` receivers, so each line gets the
documented `// NX_ALLOW_VALUE` annotation instead of relaxing the guard or
filtering the tree. The app rollback test gets its programmatic logging worker
spec marked explicit, so the fault-injection run used by the coverage tier
exercises the required-thread rollback instead of skipping it.

## Non-goals

- No pre-commit build or test run: the hooks stay in the seconds range.
- No new coverage floors; the tier reuses the existing ratchet.
