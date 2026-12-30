# Spec Delta

## MODIFIED Requirements

### Requirement: Logger configurations are created as immutable validated values

Each public logger config SHALL have an immutable `Validated*Config` counterpart in its owning logger header with private storage, read-only accessors, a nested `Builder` and static validated `from_json`/`to_json`; merged logger settings map through the file/console/COM settings factories, while `ValidatedLogDaemonConfig` uses its builder or validated JSON. Raw top-level construction DTOs SHALL be absent without shims (ADR 0120).

#### Scenario: Validated types are declared in existing owner headers

- **WHEN** the public logging headers are inspected
- **THEN** the four `Validated*Config` types live in `file_logger.hpp`, `console_logger.hpp`, `com_logger.hpp` and `log_daemon_config.hpp`, the three logger settings factories live in the three logger headers, and no new public header or header-count change is introduced

#### Scenario: Validated types expose no public data members

- **WHEN** the config API registry/gate scans validated types
- **THEN** each validated type has zero public data members, private immutable storage and read-only accessors returning the nested policy/placement/path values

#### Scenario: Factories validate complete configs

- **WHEN** the nested builders, validated JSON factories or settings factories construct a valid logger config
- **THEN** it returns a `Validated*Config` preserving every field value and nested policy

#### Scenario: Factories reject every invalid config atomically

- **WHEN** builder/JSON input has an overlong/empty path, invalid throttle, custom rotation without period, invalid worker/main thread spec or other existing invariant violation
- **THEN** the factory returns `InvalidArgument` with the existing canonical field reason and produces no validated value

#### Scenario: Validated values are immutable and movable

- **WHEN** code copies or moves a validated config
- **THEN** its value semantics hold, no public setter or mutable field exists, and modifying source builder/policy values does not alter the validated value

### Requirement: Logger invariants have one source and loggers accept validated configs

All logger config invariants SHALL be centralized in one private validation unit used by builders, validated JSON and settings factories; loggers SHALL expose only `initialize(const Validated*Config&, ...)` and settings overloads that map to validated values, without raw-config overloads, shims or behavior changes (ADR 0120).

#### Scenario: One validation unit defines all invariants

- **WHEN** validation tests scan/execute the logger config validation unit
- **THEN** string/path bounds, throttle, rotation, retention, poll interval and ThreadSpec rules live there once and are shared by all builders and factories

#### Scenario: Initializers consume validated configs without revalidation

- **WHEN** `FileLogger`, `ConsoleLogger` or `ComLogger` initializes from a `Validated*Config`
- **THEN** the logger uses the validated fields directly, starts the same worker/rotation/retention behavior, and retains capacity/parameter checks where template-specific

#### Scenario: Legacy raw-config initializers delegate safely

- **WHEN** manifest/config callers use builder, validated JSON or settings factories instead of removed raw initializers
- **THEN** the shared validation unit reports the same `InvalidArgument`/field diagnostics, raw overloads are absent and no compatibility shim remains

#### Scenario: Settings mapping produces validated configs

- **WHEN** the file/console/COM `make_validated_*_config(const Settings&)` helpers and the `initialize(const Settings&)` overloads run
- **THEN** settings mapping returns validated configs directly with identical defaults, redaction, diagnostics and errors, and the retained convenience overloads validate internally before delegating to the validated initializers

#### Scenario: LogDaemon validates before startup

- **WHEN** `nexigen-logd` loads validated JSON or builds via `ValidatedLogDaemonConfig::Builder`/validated JSON parsing
- **THEN** it obtains `ValidatedLogDaemonConfig` before applying the main thread spec, preserving existing errors and behavior
