# Spec Delta

## ADDED Requirements

### Requirement: Test-cycle wall-time budgets are documented and report-only

The repository SHALL record report-only wall-time budgets for each canonical
matrix cell and each canonical coverage tier in `quality/test-cycle-budget.tsv`,
and a report-only check SHALL compare measured wall times against those budgets.
A budget overrun SHALL be reported with scope, measured seconds and budget, and
SHALL NOT fail a cell, tier, gate or release bar or be used as a timing
assertion.

#### Scenario: Budget overrun is reported without failing

- **WHEN** a passing matrix cell or coverage tier exceeds its documented wall-time budget
- **THEN** the report names the scope, measured seconds and budget, and the exit status remains green

#### Scenario: Budget report self-test validates the contract without a build

- **WHEN** the report-only check runs in self-test mode without a build tree
- **THEN** it validates the strict budget grammar, known scopes, positive budgets, missing-observation handling and non-failing overrun reporting
