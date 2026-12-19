# Tasks

## 1. Purpose prose updates

- [x] 1.1 Edit the Purpose prose in `openspec/specs/app/runtime/spec.md` to replace the legacy lifecycle label with `TelemetryCore`; verify `grep -n "Infrastructure" openspec/specs/app/runtime/spec.md` returns no match and the Purpose still describes the application facade lifecycle.
- [x] 1.2 Edit the Purpose prose in `openspec/specs/app/settings/spec.md` to replace `Infrastructure::initialize` with `Application::create`/`TelemetryCore::initialize`; verify no `Infrastructure` remains in the file.
- [x] 1.3 Edit the Purpose prose in `openspec/specs/examples/suite-demo/spec.md` to describe `TelemetryCore`-based applications instead of `Infrastructure`-based applications; verify no legacy token remains in the Purpose.
- [x] 1.4 Edit the scenario title in `openspec/specs/com/service-management/spec.md` from the legacy Infrastructure wording to `Background threads pin to background cores`; verify the file contains no `Infrastructure` token and `openspec validate spec-naming-sync --strict` accepts the direct edit.

## 2. Delta spec validation

- [x] 2.1 Review the five delta spec files under `openspec/changes/spec-naming-sync/specs/` and verify each contains the complete MODIFIED requirement blocks (header through all scenarios) with only the legacy terminology changed; verify `grep -rn "Infrastructure" openspec/changes/spec-naming-sync/specs` returns no matches.
- [x] 2.2 Run `openspec validate spec-naming-sync --strict` and verify the change validates with no new warnings beyond pre-existing specification warnings.

## 3. Verification

- [x] 3.1 Verify requirement and scenario counts are unchanged (`python3 cmake/check_architecture_docs.py --root .` reports ok with unchanged facts) and run `scripts/run-quality-gates.sh`.
- [x] 3.2 Run the full sequential test matrix `scripts/run-test-matrix.sh -j 64` and verify 100% unit tests pass under Debug, Release (`-O3 -march=native -flto` with latency gates), TSan and ASan/UBSan in both COM-free and COM cells; confirm no `include/` header changes (no Doxygen updates required) and no architecture Mermaid changes.
- [x] 3.3 Confirm `git status --porcelain` and `git diff --stat` show only the specification/planning Markdown files for this change.

## Workflow follow-up

- Archive the change after review; confirm all eight main specs have no remaining `Infrastructure` label and re-run `openspec validate` and the quality gates.
