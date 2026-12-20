# Design

## Context

Wave 2 (`scenario-traceability-wave2`, ADR 0066) closed with 431 bound
scenarios / 4 348 = 9.91 %, global floor 9.91, `com` floor 36.54 and `exec`
floor 20.04 because two specs contain duplicate `Scenario:` headings. Existing
tests already verify both semantic occurrences; only the headings collide and
the map keys by `(capability, scenario)`.

## Decisions

### D1. Disambiguate the two duplicate headings only

Use MODIFIED requirement deltas for the two owning requirements and rename one
duplicate heading per spec:

- `com/publish-subscribe` / `Reusable schema announcer`:
  `a late consumer learns the schema from an announcer`.
- `exec/process-supervision` / `RT priority capability is opt-in`:
  `A failed capability drop starts nothing`.

The first occurrences (`Producer-announced payload schema` and
`Child credentials are dropped before exec`) keep their existing headings and
annotations. No requirement prose, behavior, requirement name, other scenario
or scenario count changes.

### D2. Bind both newly distinct scenarios beside existing checks

Add one canonical annotation each:

- `tests/com/com_vocabulary_test.cpp`, `test_schema_announcer`, beside the
  late-subscriber receive assertion:
  `// @scenario com/publish-subscribe#a late consumer learns the schema from an announcer`
- `tests/exec/execution_manager_test.cpp`, `test_rt_capability`, beside the
  forced capability-drop failure assertion:
  `// @scenario exec/process-supervision#A failed capability drop starts nothing`

No new test/binary is required. `quality/scenario-map.tsv` regenerates to
**433 data rows**: `com/publish-subscribe` 73, `exec/process-supervision` 78,
overall 433 / 4 348 = 9.96 % (9.9586 %), residual 3 915. All scenario headings
are unique per capability (4 348 unique keys).

### D3. Ratchet rows and ADR

Update only the three affected `traceability.scenario` rows in
`quality/ratchet.tsv` (floors truncated down from measured shares; target 100.0
dated 2027-03-31; ADR 0067):

```
traceability.scenario	-	9.95	100.0	2027-03-31	0067-disambiguate-scenario-headings.md
traceability.scenario	com	37.05	100.0	2027-03-31	0067-disambiguate-scenario-headings.md
traceability.scenario	exec	20.26	100.0	2027-03-31	0067-disambiguate-scenario-headings.md
```

Keep `app` 40.82 (ADR 0066), `core` 8.63, `canopen` 8.10, `hw` 7.29 and
`synchro` 100.0 byte-identical. Add
`docs/adr/0067-disambiguate-scenario-headings.md` recording the rename,
bindings, ratchet rows and verification; add a follow-up cross-reference in
ADR 0066.

### D4. Documentation and wave-2 amendment

Sync `docs/agents/quality-gates.md`, `docs/architecture.md` traceability row,
`docs/project-brief.md`, `docs/project-overview.md`,
`docs/project-overview-rus.md` (+ regenerated `.doc`),
`quality/traceability.tsv` scenario note and `CHANGELOG.md` to the 433 / 9.96 %
/ floors 9.95, 37.05, 20.26 / residual 3 915 state. The archived
`scenario-traceability-wave2` change carries an append-only `amendment.md`
recording its actual closure counts and annotating every stale as-planned
figure with a pointer to the amendment.

### D5. Verification

`gen_scenario_map.py --self-test/--check`, `check_ratchet.py`,
`check_traceability.py`, `check_complexity.py --threshold 15`,
`check_docs_links.py`, `check_architecture_docs.py --root .`,
`check_vocabulary.py`, `scripts/run-quality-gates.sh`, `openspec validate
disambiguate-scenario-headings --strict`, and affected `nexigen_com_tests` /
`nexigen_exec_tests` in COM and COM-free builds. No production/API/behavior,
coverage, compile-budget or unrelated ratchet changes.
