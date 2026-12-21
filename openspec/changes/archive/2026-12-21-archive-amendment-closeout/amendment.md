# Amendment

Date: 2026-12-21
Status: Append-only correction record; historical implementation text unchanged.

## Post-archive fact correction

This change closed with `adrs` 67 and `archived_changes` 350. The follow-up
change `scenario-traceability-wave3` added ADR 0069 (ADRs 67 -> 68) and
archived after it (archived_changes 350 -> 351), so the archived-facts
contract now expects:

adrs: 68
archived_changes: 351

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, scenarios 4 351.

## Subsequent archive fact correction

The follow-up `tidy-critical-burndown` archived and raised the tree total to 352 archived changes, so the archived-facts contract now expects:

archived_changes: 352

All other archived facts remain unchanged: modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 525, scenarios 4 351, ADRs 68.
