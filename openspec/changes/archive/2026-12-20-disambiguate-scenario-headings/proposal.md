# Proposal

## Why

`scenario-traceability-wave2` bound 431 / 4 348 scenarios (9.91 %) instead of
the planned 433 because two capability specs contained verbatim duplicate
`Scenario:` headings:

- `com/publish-subscribe`: `a late consumer learns the schema` appears twice;
- `exec/process-supervision`: `A failed drop starts nothing` appears twice.

The authoritative denominator counts both heading occurrences, while the
scenario map keys rows by `(capability, scenario)` and enforces one canonical
annotation per pair, so the duplicate occurrences could not be bound
separately. A small spec-cleanup change disambiguates the two headings without
changing behavior, adds the two canonical annotations beside the already
existing verifier assertions, and completes the wave-2 ratchet to the original
measured target values.

## What Changes

- Rename the duplicate scenario headings through MODIFIED requirement deltas:
  - `com/publish-subscribe` / `Reusable schema announcer`:
    `a late consumer learns the schema` ->
    `a late consumer learns the schema from an announcer`;
  - `exec/process-supervision` / `RT priority capability is opt-in`:
    `A failed drop starts nothing` ->
    `A failed capability drop starts nothing`.
  Behavior, requirement prose and all other scenarios are unchanged; the total
  scenario heading count stays 4 348.
- Add the two canonical `@scenario` annotations beside the existing
  deterministic checks in `tests/com/com_vocabulary_test.cpp` and
  `tests/exec/execution_manager_test.cpp`; both scenarios were already
  verified under the shared duplicate heading.
- Raise the scenario ratchet rows to the measured shares:
  global `9.91 -> 9.95`, `com` `36.54 -> 37.05`, `exec` `20.04 -> 20.26`
  (ADRs 0067); keep `app` 40.82 (ADR 0066), `core` 8.63, `canopen` 8.10,
  `hw` 7.29 and `synchro` 100.0 unchanged. Regenerate
  `quality/scenario-map.tsv`: **433 data rows**, residual **3 915**.
- Add `docs/adr/0067-disambiguate-scenario-headings.md`, update the
  scenario-traceability rows/stats in `docs/agents/quality-gates.md`,
  `docs/architecture.md`, `docs/project-brief.md`, both project overviews
  (+ regenerated Russian `.doc`), `quality/traceability.tsv` and
  `CHANGELOG.md`; cross-reference ADR 0067 from ADR 0066. The wave-2 archived
  change receives its append-only `amendment.md` separately.
- No production edits and no behavioral/spec-intent changes.

## Capabilities

### Modified Capabilities

- `com/publish-subscribe`: rename the duplicate late-consumer scenario heading
  under `Reusable schema announcer`.
- `exec/process-supervision`: rename the duplicate failed-drop scenario heading
  under `RT priority capability is opt-in`.

## Impact

- **Files:** `openspec/specs/{com/publish-subscribe,exec/process-supervision}/spec.md`,
  two existing test files, `quality/{ratchet.tsv,traceability.tsv}`,
  `docs/adr/0066-...`, `docs/adr/0067-...`, quality/architecture/overview docs,
  Russian `.doc`, `CHANGELOG.md`, and the wave-2 archived amendment.
- **No production edits:** no `include/`, `src/`, `tools/`, targets, coverage
  exclusions or compile budgets.
- **Expected facts after archive:** modules 19, headers 620 (567 + 53),
  `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 524,
  scenarios 4 348 unchanged; ADRs 65 -> 66, archived changes 345 -> 346.
