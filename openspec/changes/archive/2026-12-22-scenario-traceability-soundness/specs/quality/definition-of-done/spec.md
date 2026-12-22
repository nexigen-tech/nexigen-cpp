# Spec Delta

## ADDED Requirements

### Requirement: Scenario annotations resolve to verified evidence

Every `@scenario` annotation SHALL resolve statically to exactly one registered CTest owner or validated `ci:` evidence, and every map binding SHALL appear in the capability traceability row; unresolved, ambiguous, duplicate or unlisted bindings SHALL fail the scenario-map gate. A `ci:` identifier SHALL resolve through `quality/ci-evidence.tsv` to a workflow job step running the annotated source. `--check` SHALL fail on drift from `quality/scenario-map.tsv` without rewriting it.

#### Scenario: Unresolvable annotation source fails

- **WHEN** an `@scenario` annotation source cannot be resolved to a registered CTest or validated `ci:` evidence
- **THEN** the scenario-map gate exits non-zero naming the source and line

#### Scenario: Ambiguous annotation owner fails

- **WHEN** an annotation source resolves to more than one registered CTest or validated `ci:` evidence owner
- **THEN** the scenario-map gate exits non-zero naming the source and candidate owners

#### Scenario: Duplicate scenario annotation fails

- **WHEN** two annotations name the same `capability#scenario`
- **THEN** the scenario-map gate exits non-zero naming the capability, scenario and both sources

#### Scenario: Stale scenario map fails

- **WHEN** the committed `quality/scenario-map.tsv` differs from the regenerated rows
- **THEN** `--check` exits non-zero naming the changed row count and does not rewrite the file

#### Scenario: Capability map omits scenario owner

- **WHEN** the resolved owner of a bound scenario is absent from that capability's `quality/traceability.tsv` row
- **THEN** the scenario-map gate exits non-zero naming the capability and owner

#### Scenario: CI evidence resolves to a workflow job step

- **WHEN** an annotation owner is `ci:<id>` and `quality/ci-evidence.tsv` maps it to a workflow job whose step runs the annotated source
- **THEN** the scenario-map gate accepts the binding and the traceability gate accepts the `ci:<id>` identifier

#### Scenario: Unvalidated CI evidence fails

- **WHEN** a `ci:<id>` identifier is absent from `quality/ci-evidence.tsv` or no matching workflow job step runs the annotated source
- **THEN** the scenario-map gate exits non-zero naming the identifier, workflow and job
