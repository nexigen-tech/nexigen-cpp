# Spec Delta

## MODIFIED Requirements

### Requirement: Quickstart application stays within the line budget

The project SHALL provide a runnable `ex_app_quickstart` under `examples/app/` whose `main` body,
excluding includes, blank lines, and comments, is at most 30 lines. It SHALL use `Application<Policy>` with
`TimeBaseMode::Embedded`, require `--app-id`, subscribe to one input service, and either print the
received value or publish a transformed value on one output service.

#### Scenario: Main body is small

- **WHEN** the example source is measured between the opening and closing braces of `main`, excluding includes, blank lines, and comments
- **THEN** the body is at most 30 lines

#### Scenario: Standalone run does not need chronod

- **WHEN** the example starts with `--app-id` and without `nexigen-chronod` or the ExecutionManager
- **THEN** the embedded time base is published, the infrastructure initializes, and the example reaches its run loop

#### Scenario: Missing app id is rejected

- **WHEN** the example starts without `--app-id`
- **THEN** it prints the `--app-id` diagnostic and exits non-zero before creating the infrastructure
