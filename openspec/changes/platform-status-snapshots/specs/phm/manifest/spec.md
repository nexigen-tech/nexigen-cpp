# Spec Delta

## ADDED Requirements

### Requirement: Optional per-process health service

A supervised process entry SHALL accept an optional `health_service` string. When empty, the effective health service SHALL be `<service_name>/health`, matching the application supervision health convention (for example `Nexigen/<run_id>/PHM/<app_id>/health`). A non-empty value SHALL override the derived name and fail validation with `InvalidArgument` when it is not a valid service name. The field SHALL round-trip through JSON and appear in `SupervisedProcess`/`PhmManifest` diagnostics.

#### Scenario: Default health service follows the checkpoint service

- **WHEN** a manifest entry names checkpoint service `Nexigen/run-7/PHM/SIM_RECV` and omits `health_service`
- **THEN** the resolved health service is `Nexigen/run-7/PHM/SIM_RECV/health` and diagnostics name that effective health service

#### Scenario: Explicit health service overrides the default

- **WHEN** an entry sets `health_service` to `Nexigen/run-7/PHM/SIM_RECV/custom-health`
- **THEN** the resolved health service is the configured value and no default suffix is appended

#### Scenario: Health service round-trips and renders

- **WHEN** a manifest with a configured and an omitted `health_service` passes through `to_json`/`from_json`, `to_string()`, and `std::format("{}", ...)` for both `SupervisedProcess` and `PhmManifest`
- **THEN** the configured value is preserved, the omitted value stays empty, and the diagnostics name the effective health service and match formatter output

#### Scenario: Invalid health service is rejected

- **WHEN** an entry declares a non-empty `health_service` that is not a valid service name
- **THEN** manifest validation fails with `InvalidArgument` and the daemon starts no supervision

#### Scenario: Hostile health-service JSON is ignored

- **WHEN** `from_json` receives a non-string `health_service` or a non-object process entry
- **THEN** the destination process keeps its previous `health_service` and no exception escapes

### Requirement: Claim gating stays explicit opt-in

The PHM daemon SHALL gate checkpoints on a verified identity claim only for manifest entries that explicitly declare `expected_uid`. Entries without `expected_uid` SHALL accept checkpoints without a claim, including when `health_service` is configured or overridden. Adding `health_service` SHALL NOT introduce default claim checking, claim publishing, or a new claim channel; application claim wiring SHALL remain opt-in through explicit claim settings (empty by default publishes no claim).

#### Scenario: Entry with expected_uid still requires a verified claim

- **WHEN** an entry declares `expected_uid` and its process emits checkpoints before a verified claim
- **THEN** the daemon rejects those checkpoints and reports `claim_verified=false` until a matching claim is verified

#### Scenario: Entry without expected_uid requires no claim

- **WHEN** an entry omits `expected_uid` and configures `health_service`
- **THEN** the process's checkpoints are accepted without any claim being published or required

#### Scenario: Default application settings do not add claim wiring

- **WHEN** an application loads default supervision settings without an explicit claim channel/event block
- **THEN** the application publishes no identity claim and claim wiring remains disabled
