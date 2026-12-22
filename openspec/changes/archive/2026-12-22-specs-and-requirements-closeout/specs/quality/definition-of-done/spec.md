# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: The release bar is ten named gates`
- TO: `### Requirement: The release bar is twelve named gates`

## MODIFIED Requirements

### Requirement: The release bar is twelve named gates

A release SHALL claim the quality bar only when all twelve gates are green on `HEAD`: coverage, measurement, flake, static-depth, fuzzing, mutation, latency, traceability, safety, maintainability, header-cost, and supply-chain. The gates SHALL be runnable as one command and each SHALL name its owner.

#### Scenario: All gates green

- **WHEN** every gate exits zero on `HEAD`
- **THEN** the release may claim the bar and the gate report lists twelve green gates

#### Scenario: One gate red

- **WHEN** any gate exits non-zero
- **THEN** the bar is not met and the failing gate is named in the report

### Requirement: Maintainability and vocabulary budgets are enforced

The fan-in of every public header outside the declared foundational set SHALL stay at or below 150, the header-to-`.cpp` ratio SHALL stay within the recorded shrink-only ceiling in `quality/build-budget.tsv` with no dated target, cyclomatic complexity SHALL stay at or below 15, and no term SHALL carry more than one meaning across modules without a glossary entry that disambiguates it.

#### Scenario: Fan-in ceiling

- **WHEN** a public header outside the foundational set is included by more than 150 maintained files
- **THEN** the budget gate exits non-zero and names the header

#### Scenario: Foundational set is capped

- **WHEN** the foundational header list grows beyond eight entries or an entry loses its reason
- **THEN** the budget gate exits non-zero

#### Scenario: Header-ratio ceiling

- **WHEN** the header-to-`.cpp` ratio exceeds the recorded `header_ratio` ceiling
- **THEN** the budget gate exits non-zero and reports both counts and the ceiling

#### Scenario: Overloaded term without a glossary entry

- **WHEN** a maintained symbol reuses a contested term the glossary marks as avoided
- **THEN** the vocabulary gate exits non-zero and names the symbol and the glossary entry
