# Spec Delta

## ADDED Requirements

### Requirement: Header source size is budgeted and shrink-only

Headers under `include/nexigen/` exceeding 1 000 lines SHALL be listed in `cmake/header-size-budget.tsv` with a line ceiling, deadline and reason, and SHALL also have a closure budget row in `cmake/header-closure-budget.tsv`. A missing, stale or expired row, growth above the ceiling, a new row above `# ceiling`, or a count below the ceiling without lowering it SHALL fail the header-size gate naming the header and counts.

#### Scenario: Header over threshold needs a budget row

- **WHEN** a header under `include/nexigen/` exceeds 1 000 lines and has no row in `cmake/header-size-budget.tsv`
- **THEN** the header-size gate exits non-zero naming the header and its line count

#### Scenario: Header growth above budget fails

- **WHEN** a listed header's measured line count exceeds its recorded ceiling
- **THEN** the header-size gate exits non-zero naming the header, measured count and ceiling

#### Scenario: Shrinking below budget lowers the ceiling

- **WHEN** a listed header's count falls below its recorded ceiling but remains above 1 000 lines
- **THEN** the header-size gate exits non-zero until the ceiling is lowered to the measured count

#### Scenario: Stale or expired budget row fails

- **WHEN** a listed header falls to 1 000 lines or fewer, or its deadline has passed
- **THEN** the header-size gate exits non-zero naming the stale or expired row and header

#### Scenario: New row above ceiling fails

- **WHEN** the registry has more rows than its recorded `# ceiling` value
- **THEN** the header-size gate exits non-zero naming the row count and ceiling

#### Scenario: Size-budgeted header has a closure budget row

- **WHEN** a header listed in `cmake/header-size-budget.tsv` has no row in `cmake/header-closure-budget.tsv`
- **THEN** the header-size gate exits non-zero naming the header
