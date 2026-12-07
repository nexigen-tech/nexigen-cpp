# Quality gates

The repository has five fast static gates and one measured coverage gate. All of
them already run in CI; this page describes the local wiring so a commit cannot
carry a violation that CI later rejects.

## Install

```sh
scripts/install-git-hooks.sh
```

The installer point `core.hooksPath` at `.githooks/` (no files are copied to
`.git/hooks`), marks the hook scripts executable, and reports any missing tool.
It is idempotent.

## What runs where

| Gate | Script | Scope |
|---|---|---|
| Complexity (CCN ≤ 15) | `cmake/check_complexity.py` | `include/ src/ tests/ tools/ benchmarks/` |
| Naming (PascalCase types) | `cmake/check_naming.py` | tracked C++ sources |
| Result value (`.value()`) | `cmake/check_result_value.py` | tracked C++ sources |
| JSON field vocabulary | `cmake/check_json_field_vocabulary.py` | `--root .` |
| Safety traceability | `cmake/check_safety_traceability.py` | mandate table |
| Coverage floors | `cmake --build <dir> --target coverage` | per-module line coverage |

`benchmarks/` is part of the complexity contract: the storage benchmark is a
measurement tool, not an exemption. The three runner paths and the MCAP scan
path are decomposed onto `benchmarks/recorder/run_common.hpp` and stay within
the CCN budget.

## Hooks

- `pre-commit` — `clang-format --dry-run --Werror` over the staged C++ files,
  then the five static gates over the whole tree.
- `pre-push` — the same five static gates over the whole tree (no build, no
  formatter).

The hooks and `scripts/validate.sh` share the same runner:
`scripts/run-quality-gates.sh`.

## Bypass

```sh
SKIP_QUALITY_GATES=1 git commit ...
```

This skips both stages. The pre-push hook still runs the whole-tree gates, so an
emergency commit cannot be pushed without the checks unless the variable is set
again.

## Coverage

```sh
scripts/validate.sh --tier coverage
```

Configures `build-coverage` with `-DNEXIGEN_ENABLE_COVERAGE=ON`, builds it, and
runs the `coverage` target. Its `--module-fail-under` values are a ratchet: raise
one only together with new tests.

## CI

`.github/workflows/ci.yml` runs the same scripts (the `Complexity` job builds
the `complexity-check` target, and the coverage job runs the gated target), so a
green local hook is the same verdict as CI, one round-trip earlier.

### Opt-in real-cgroup job

`nexigen_exec_time_budgets_tests` runs its real-hierarchy check on a delegated
cgroup v2 subtree when one is available and skips otherwise, so the default
container CI stays portable. Dispatch the `real-cgroup` job manually
(`workflow_dispatch` with `real_cgroup: true`) on a runner carrying the
`nexigen-cgroup` label; it sets `NEXIGEN_REQUIRE_REAL_CGROUP=1`, which turns an
unavailable delegation into a test failure instead of a skip.
