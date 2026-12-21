# Amendment

Date: 2026-12-21
Status: Append-only correction record; historical implementation text unchanged.

## Post-archive fact correction

This change closed with `archived_changes` `346 → 347`. The follow-up change
`disambiguate-remaining-scenario-headings` archived after it and raised the
tree total to 348, so the archived-facts contract now expects:

archived_changes: 348

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, scenarios 4 350, ADRs 67.

## Subsequent archive fact correction

The follow-up `quick-hygiene-closeout-wave2` then added the duplicate-heading
uniqueness scenario and archived, raising the tree totals to:

scenarios: 4351
archived_changes: 349

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, ADRs 67.

## Subsequent archive fact correction

The follow-up `archive-amendment-closeout` then archived and raised the tree
total to 350 archived changes, so the archived-facts contract now expects:

archived_changes: 350

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, scenarios 4 351, ADRs 67.

## Subsequent archive fact correction

The follow-up `scenario-traceability-wave3` added ADR 0069 and archived,
raising the tree totals to:

adrs: 68
archived_changes: 351

All other archived facts remain unchanged: modules 19, headers 620 (567 public
+ 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements
1 525, scenarios 4 351.

## Subsequent archive fact correction

The follow-up `tidy-critical-burndown` archived and raised the tree total to 352 archived changes, so the archived-facts contract now expects:

archived_changes: 352

All other archived facts remain unchanged: modules 19, headers 620 (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 525, scenarios 4 351, ADRs 68.

## Final archive fact correction

The successor archives through `mutation-wave1` raised the current tree facts. The archived-facts contract now expects:

scenarios: 4351
adrs: 69
archived_changes: 353

All other archived facts remain unchanged: modules 19, headers_total 620, headers_public 567, headers_detail 53, source_cpp 249, cli_tools 20, capabilities 198, requirements 1525.

## Successor archive correction (2026-12-21 enforce-archived-facts)

Date: 2026-12-21
Status: accepted

The successor archive `enforce-archived-facts` raised the current tree facts. Current values:

requirements: 1526
scenarios: 4356
adrs: 70
archived_changes: 354

## Successor archive correction (2026-12-21 scenario-traceability-wave4)

Date: 2026-12-21
Status: accepted

The successor archive `scenario-traceability-wave4` raised the current tree facts. Current values:

requirements: 1526
scenarios: 4356
adrs: 71
archived_changes: 355

## Final archive fact correction — logging-latency-gate-25ns

The successor archive `logging-latency-gate-25ns` raised the current tree facts. The archived-facts contract now expects:

requirements: 1526
scenarios: 4356
adrs: 72
archived_changes: 356

All other archived facts remain unchanged: modules 19, headers_total 620, headers_public 567, headers_detail 53, source_cpp 249, cli_tools 20, capabilities 198.

## Successor archive correction (2026-12-21 canview-default-timebase)

Date: 2026-12-21
Status: accepted

The successor archive `canview-default-timebase` raised the current tree facts. Current values:

adrs: 73
archived_changes: 357

## Successor archive correction (2026-12-21 shrink-module-namespace-exceptions)

Date: 2026-12-21
Status: accepted

The successor archive `shrink-module-namespace-exceptions` raised the current tree facts. Current values:

adrs: 74
archived_changes: 358

## Successor archive correction (2026-12-21 layering-review-rules-gate)

Date: 2026-12-21
Status: accepted

The successor archive `layering-review-rules-gate` raised the current tree facts. Current values:

requirements: 1527
scenarios: 4360
adrs: 75
archived_changes: 359

## Public-surface and definitions shrink correction (2026-12-21 public-surface-and-definitions-shrink)

Date: 2026-12-21
Status: accepted

The successor archive `public-surface-and-definitions-shrink` updated the current tree facts. Current values:

headers_total: 608
headers_public: 556
headers_detail: 52
requirements: 1527
scenarios: 4360
adrs: 76
archived_changes: 360
