# Design

## Context

Eight capability specs still use the removed `Infrastructure`/`InfrastructurePolicy` vocabulary after the runtime split into the `Application<Policy>` facade and `TelemetryCore<Policy>` kernel. OpenSpec delta specs can modify Requirements and Scenarios, but cannot replace an existing capability's Purpose prose; the CLI instructions explicitly require editing the main spec Purpose directly. The change is editorial at the normative-spec layer and must not alter APIs, behavior or requirement/scenario counts.

## Goals / Non-Goals

**Goals:**

- Replace every legacy `Infrastructure`/`InfrastructurePolicy` label in the eight affected capabilities with the ownership-correct `Application`/`TelemetryCore`/`TelemetryCorePolicy` term.
- Preserve every existing requirement text, scenario, ID and behavior statement except for the terminology replacement.
- Use capability delta specs for five capabilities and direct main-spec edits for Purpose prose and the one scenario-title rename that OpenSpec delta validation cannot apply without retaining the old legacy title.

**Non-Goals:**

- Reworking requirement wording, splitting long requirements, or removing pre-existing OpenSpec warning debt.
- Changing code, public headers, CMake targets, examples, tests or gates.
- Renaming capabilities, module paths or spec directories.

## Decisions

1. **Ownership-based terminology.** Map facade/application-level prose to `Application`; map kernel lifecycle, policy hook contract, provider/meter binding and background-thread ownership to `TelemetryCore`; map `InfrastructurePolicy` to `TelemetryCorePolicy`. The example specs describe their applications as creating their own `TelemetryCore` from settings, matching the actual example sources.
2. **Delta specs carry full MODIFIED requirement blocks.** For `app/policies`, `logging/composite-logger`, `examples/suite-2-apps`, `examples/suite-demo` and `examples/simulation-suite`, copy each affected requirement block in full (header through all scenarios) and edit only the legacy tokens so archive-time replacement cannot lose detail.
3. **Purpose and scenario-title edits are direct main-spec edits.** Because a delta spec's `## Purpose` is ignored for existing capabilities, the implementation edits Purpose prose directly in `openspec/specs/app/runtime/spec.md`, `openspec/specs/app/settings/spec.md` and `openspec/specs/examples/suite-demo/spec.md`. OpenSpec MODIFIED validation also refuses to rename an existing scenario without retaining its old name, so the `com/service-management` scenario title is edited directly in `openspec/specs/com/service-management/spec.md`. No delta file is created for app/runtime, app/settings or com/service-management because their requirements do not change.
4. **Counts stay stable.** Every edit replaces one term with another on the same line; requirement and scenario counts in the generated architecture facts stay unchanged. The main spec wording is the only merge effect after archive.

Memory/concurrency: no runtime, concurrent, atomic, memory-layout or latency behavior is touched; this change edits normative Markdown prose only.

## Risks / Trade-offs

- **Partial MODIFIED blocks lose scenarios at archive** → copy the complete existing requirement block and verify no `Infrastructure` remains in the archived main specs.
- **Purpose edits bypass delta merge** → list the three direct Purpose edits as explicit implementation tasks and check them after archive.
- **Pre-existing long-requirement warnings** → do not split or rewrite unrelated requirements; strict validation of touched capability deltas must pass without adding new warnings.
