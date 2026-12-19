# Proposal

## Why

Active documentation now uses `Application<Policy>` and `TelemetryCore<Policy>`, but eight normative capability specs still name the removed `Infrastructure`/`InfrastructurePolicy` vocabulary. The documentation-only `docs-desync-sync` change could not edit normative requirements, so the legacy name remains a source of confusion for readers and implementers.

## What Changes

- Update the eight capability specs that still contain the legacy `Infrastructure` label, mapping the label to `Application` or `TelemetryCore` by ownership:
  - `app/runtime`, `app/settings` — purpose prose edited directly in the main specs (OpenSpec delta specs cannot modify an existing capability's Purpose);
  - `app/policies`, `logging/composite-logger`, `examples/suite-2-apps`, `examples/suite-demo`, `examples/simulation-suite` — requirement and scenario text through capability delta specs (the `examples/suite-demo` purpose line is edited directly in the main spec);
  - `com/service-management` — the scenario title is edited directly in the main spec (OpenSpec MODIFIED blocks cannot rename a scenario).
- Replace `InfrastructurePolicy` with `TelemetryCorePolicy` where the spec names the policy contract.
- Keep behavior, requirements, scenario counts, identifiers and public APIs unchanged; this is a terminology sync only.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `app/policies`: use `TelemetryCorePolicy` and `TelemetryCore` in policy requirement and scenario text.
- `examples/suite-2-apps`: use the current runtime type in its application scenario.
- `examples/suite-demo`: use the current runtime type in its purpose, requirement and scenarios.
- `examples/simulation-suite`: use the current runtime type in its application scenario.
- `logging/composite-logger`: use `TelemetryCorePolicy`/`TelemetryCore` in meter-binding requirement and scenario text.

## Impact

- Five delta spec files under `openspec/changes/spec-naming-sync/specs/` plus direct main-spec edits in `openspec/specs/app/runtime/spec.md`, `openspec/specs/app/settings/spec.md`, `openspec/specs/examples/suite-demo/spec.md` (purpose prose) and `openspec/specs/com/service-management/spec.md` (scenario title); upon archive the eight main specs receive the terminology update.
- No C++ sources, headers, CMake targets, tests, tools, gates or runtime behavior change.
- Runtime/latency/memory impact: none; the change edits normative specification prose only.
