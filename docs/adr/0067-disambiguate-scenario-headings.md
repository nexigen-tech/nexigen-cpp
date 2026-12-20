# ADR 0067: Disambiguate duplicate scenario headings and complete wave-2 bindings

- **Status:** Accepted
- **Date:** 2026-12-20
- **Change:** `disambiguate-scenario-headings`
- **Decision:** Rename the two verbatim duplicate scenario headings through
  MODIFIED requirement deltas, bind both newly distinct scenarios beside their
  existing verifier assertions, and raise the affected scenario floors to the
  now-achievable measured shares (433 / 4 348 = 9.96 %, floors global 9.95,
  `com` 37.05, `exec` 20.26).
- **Gates:** `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `scripts/run-quality-gates.sh`,
  `openspec validate disambiguate-scenario-headings --strict`, affected
  `nexigen_com_tests` / `nexigen_exec_tests` in COM and COM-free builds.

## Context

`scenario-traceability-wave2` (ADR 0066) closed with 431 / 4 348 = 9.91 %
rather than the as-planned 433 because two capability specs carried verbatim
duplicate `Scenario:` headings:

- `com/publish-subscribe`: `a late consumer learns the schema` appeared under
  both `Producer-announced payload schema` and `Reusable schema announcer`;
- `exec/process-supervision`: `A failed drop starts nothing` appeared under
  both `Child credentials are dropped before exec` and
  `RT priority capability is opt-in`.

The denominator counts every heading occurrence (4 348), while
`gen_scenario_map.py` keys rows by `(capability, scenario)` and the binding
protocol allows one canonical annotation per pair. The two duplicate
occurrences were therefore unaddressable as separate rows, and the existing
tests already verified both semantic behaviors under the single shared heading.
The archived wave-2 change carries an append-only `amendment.md` recording its
actual closure counts and pointing every stale as-planned figure there.

## Decision

### D1. Rename the duplicate headings only

MODIFIED requirement deltas in
`openspec/changes/disambiguate-scenario-headings/specs/` rename exactly one
duplicate heading per capability:

- `Reusable schema announcer`: `a late consumer learns the schema` ->
  `a late consumer learns the schema from an announcer`;
- `RT priority capability is opt-in`: `A failed drop starts nothing` ->
  `A failed capability drop starts nothing`.

The first occurrences retain their existing headings and annotations. The
requirement prose, behavior, requirement names, other scenarios and total
scenario heading count (4 348) are unchanged; every `(capability, scenario)`
key is now unique.

### D2. Bind the two newly distinct scenarios

The two existing checks already verified the renamed behavior; this change adds
the missing canonical annotation beside each check without new tests or
targets:

- `tests/com/com_vocabulary_test.cpp`, `test_schema_announcer`, before the
  late-subscriber receive check:
  `// @scenario com/publish-subscribe#a late consumer learns the schema from an announcer`
- `tests/exec/execution_manager_test.cpp`, `test_rt_capability`, before the
  forced capability-drop failure assertion:
  `// @scenario exec/process-supervision#A failed capability drop starts nothing`

`quality/scenario-map.tsv` regenerates to **433 data rows** (`com/publish-subscribe`
73, `exec/process-supervision` 78), 433 unique annotations, global share
**9.9586 %** (floor 9.95), residual **3 915**; all 1 524 requirements / 4 348
scenario headings and module totals are unchanged.

### D3. Ratchet rows

Update only the three affected `traceability.scenario` rows in
`quality/ratchet.tsv` (floors are measured shares truncated down to two
decimals; target 100.0 dated 2027-03-31):

```
traceability.scenario	-	9.95	100.0	2027-03-31	0067-disambiguate-scenario-headings.md
traceability.scenario	com	37.05	100.0	2027-03-31	0067-disambiguate-scenario-headings.md
traceability.scenario	exec	20.26	100.0	2027-03-31	0067-disambiguate-scenario-headings.md
```

`app` 40.82 (ADR 0066) and `core` 8.63, `canopen` 8.10, `hw` 7.29, `synchro`
100.0 (ADR 0064) rows remain byte-identical. No row is lowered or removed.

### D4. Documentation and archive

Add this ADR, cross-reference the follow-up from ADR 0066, update
`docs/agents/quality-gates.md`, `docs/architecture.md` traceability row,
`docs/project-brief.md`, `docs/project-overview.md`,
`docs/project-overview-rus.md` (+ regenerated `.doc`),
`quality/traceability.tsv` scenario note and `CHANGELOG.md`. The archived
wave-2 amendment records its historical 431 closure and the follow-up result.
No production, header, API, behavior, coverage-exclusion or compile-budget
change.

## Alternatives rejected

- **Double-annotate the duplicate heading occurrences** — rejected: the map
  keys rows by `(capability, scenario)` and duplicate bindings violate the
  one-canonical-annotation rule.
- **Leave the duplicate headings and lower/pin 431 forever** — rejected:
  distinct behaviors under one heading make the scenario ids ambiguous and
  hide two real checks from the ratchet; disambiguating them requires no
  behavior change and restores the planned 433 bound share.
- **Change generator schema to count duplicate annotation strings separately**
  — rejected: scenario ids remain ambiguous and the generator validation stays
  unchanged.
- **Lower or remove an existing ratchet row** — rejected: floors only rise.

## Verification

- `quality/scenario-map.tsv`: 433 data rows; `gen_scenario_map.py --root .
  --check` reports global 9.96 % / floor 9.95, `app` 40.82/40.82, `com`
  37.06/37.05, `exec` 20.26/20.26, `core` 8.63/8.63, `canopen` 8.11/8.10,
  `hw` 7.30/7.29, `synchro` 100.00/100.00; self-test passes.
- `check_ratchet.py --root .` accepts all gates with the new three rows;
  `check_traceability.py --root .` accepts 198 capabilities;
  `check_complexity.py --threshold 15`, `check_docs_links.py`,
  `check_architecture_docs.py --root .`, `check_vocabulary.py` and
  `scripts/run-quality-gates.sh` pass.
- Affected suites pass in COM and COM-free builds; `openspec validate
  disambiguate-scenario-headings --strict` passes; after archive
  `check_architecture_docs.py --root . --write` is clean on the second run
  (ADRs 65 → 66, archived changes 345 → 346, other facts unchanged) and both
  this change and the amended wave-2 change pass `--check-change-facts`.
