# com/run-scoped-channels Specification

## Purpose

Defines the canonical run-scoped channel namespace for suite-owned nexigen components: run-id validation, nested stream derivation, override containment, no-fallback suite behavior, and the explicit standalone exception.

## Requirements

### Requirement: RunScope validates a non-empty safe run id

`nexigen::com::RunScope` SHALL be created from a non-empty run id matching the safe identifier grammar (`[A-Za-z0-9._-]`, no `..`, bounded length leaving room for nested streams and companion event suffixes). Creation SHALL reject empty, malformed, or oversized ids with `InvalidArgument`. A valid scope SHALL expose its run id, its exact `Nexigen/<run_id>` prefix, and allocation-free prefix containment checks.

#### Scenario: Valid run id produces a scope prefix

- **WHEN** `RunScope::create("run-42")` is called
- **THEN** it succeeds with `run_id` `run-42` and prefix `Nexigen/run-42`

#### Scenario: Empty run id is rejected

- **WHEN** `RunScope::create("")` is called
- **THEN** creation fails with `InvalidArgument` and no prefix is produced

#### Scenario: Unsafe run id is rejected

- **WHEN** the run id contains `/`, `..`, whitespace, a control character, or a character outside `[A-Za-z0-9._-]`
- **THEN** creation fails with `InvalidArgument`

#### Scenario: Oversized run id is rejected

- **WHEN** the run id is too long to leave room for a nested channel and a companion event suffix within the transport service-name limit
- **THEN** creation fails with `InvalidArgument`

### Requirement: RunScope derives nested and companion channel names

`RunScope::channel(stream_path)` SHALL derive `Nexigen/<run_id>/<stream_path>` for a non-empty slash-separated path of safe-id segments, e.g. `EM/Status`, `EM/State/<app>`, `PHM/<app_id>/health`, `RecorderStatus`, `Events`, `Schema`, and `Video/<stream>`. Empty segments, `.`/`..`, leading or trailing slash, a duplicated `Nexigen/` prefix, and overlong results SHALL fail with `InvalidArgument`. Companion wake services SHALL use the existing `<service>Event` suffix under the same prefix.

#### Scenario: Nested names derive under the suite prefix

- **WHEN** a `run-42` scope derives `EM/Status`, `EM/State/camera`, and `PHM/camera/health`
- **THEN** the results are `Nexigen/run-42/EM/Status`, `Nexigen/run-42/EM/State/camera`, and `Nexigen/run-42/PHM/camera/health`

#### Scenario: Companion event stays under the suite prefix

- **WHEN** a `run-42` scope derives `RecorderStatus` and its companion event
- **THEN** the names are `Nexigen/run-42/RecorderStatus` and `Nexigen/run-42/RecorderStatusEvent`

#### Scenario: Escaping or malformed stream path is rejected

- **WHEN** the stream path is empty, contains `..`, starts or ends with `/`, contains an empty segment, or includes another `Nexigen/` prefix
- **THEN** derivation fails with `InvalidArgument`

#### Scenario: Overlong derived name is rejected

- **WHEN** the derived name would exceed the transport service-name limit
- **THEN** derivation fails with `InvalidArgument` before any transport endpoint is created

### Requirement: Configured overrides must stay inside the suite scope

With an active run scope, an explicitly configured service name (settings, manifest, recorder config, supervision override, event/video topic, or CLI override) SHALL be accepted only as an absolute `Nexigen/<run_id>/...` name with at least one non-empty safe nested segment. `RunScope::resolve_explicit` SHALL return the validated name or `InvalidArgument`; out-of-scope, unscoped, sibling-run, or malformed names SHALL be rejected without fallback.

#### Scenario: Scoped override is accepted

- **WHEN** a `run-42` suite configures supervision checkpoint `Nexigen/run-42/PHM/Simulation/vector_receiver`
- **THEN** the override is accepted unchanged

#### Scenario: Legacy unscoped override is rejected

- **WHEN** a `run-42` suite configures a channel or sink service name `Nexigen/SM/TriggerIn` or `Nexigen/Log/nexigen`
- **THEN** validation fails with `InvalidArgument` and the component does not start

#### Scenario: Sibling run override is rejected

- **WHEN** a `run-42` suite configures a service name `Nexigen/run-7/Events`
- **THEN** validation fails with `InvalidArgument`

#### Scenario: Invalid override never falls back

- **WHEN** an explicit channel override is supplied but violates the suite scope
- **THEN** resolution fails with `InvalidArgument` rather than substituting the derived run-scoped name

### Requirement: Suite components derive every channel from the run scope

Every suite-owned component (EM, applications and supervision, `nexigen-recd`, `nexigen-chronod`, `nexigen-sm`, `nexigen-phmd`, and status/observability publishers) SHALL obtain a valid `RunScope` from `SuiteManifest.run_id` or `NEXIGEN_RUN_ID` and derive every control-plane, status, telemetry, event, schema, and recorder channel through it. A suite component SHALL fail startup before opening transport without a valid scope; hardcoded global constants and unscoped fallbacks SHALL be removed.

#### Scenario: Suite process derives all channels from its run id

- **WHEN** a suite with `run_id` `run-42` launches EM, applications, recorder, time-base, SM, and PHM
- **THEN** every service opened by those components begins with `Nexigen/run-42/`

#### Scenario: Suite process without a run id fails before transport

- **WHEN** a suite-managed component starts without a manifest-derived run id or `NEXIGEN_RUN_ID`
- **THEN** startup fails with `InvalidArgument` before any channel is opened

#### Scenario: Invalid inherited run id fails startup

- **WHEN** a suite process inherits an empty or malformed run id
- **THEN** startup fails and no unscoped channel is opened as a fallback

### Requirement: Telemetry and status channels are run-scoped

With an active run scope, suite telemetry and status channels SHALL be named `Nexigen/<run_id>/Log`, `Nexigen/<run_id>/Metrics`, `Nexigen/<run_id>/Tracing`, `Nexigen/<run_id>/Events`, `Nexigen/<run_id>/Schema`, `Nexigen/<run_id>/RecorderStatus` with `Nexigen/<run_id>/RecorderStatusEvent`, `Nexigen/<run_id>/Video/<stream>`, `Nexigen/<run_id>/EM/Status`, `Nexigen/<run_id>/PHM/Status`, and `Nexigen/<run_id>/SM/Status`.

#### Scenario: Telemetry streams derive from the run id

- **WHEN** a `run-42` component opens log, metric, trace, event, schema, and recorder status channels
- **THEN** the channel names are `Nexigen/run-42/Log`, `Nexigen/run-42/Metrics`, `Nexigen/run-42/Tracing`, `Nexigen/run-42/Events`, `Nexigen/run-42/Schema`, `Nexigen/run-42/RecorderStatus`, and `Nexigen/run-42/RecorderStatusEvent`

#### Scenario: Status snapshots derive from the run id

- **WHEN** EM, PHM, SM, and a video producer open status and video channels for `run-42`
- **THEN** they use `Nexigen/run-42/EM/Status`, `Nexigen/run-42/PHM/Status`, `Nexigen/run-42/SM/Status`, and `Nexigen/run-42/Video/<stream>`

### Requirement: Control-plane channels are run-scoped

With a run scope, suite control-plane channels SHALL live under `Nexigen/<run_id>/`: EM `EM/Health`, `EM/State/<app>`, `EM/StateCommand`, `EM/StateCommandEmergency`, `EM/InitialRootStateTransitionResult`; SM `SM/Health`, `SM/TriggerIn`, `SM/Preparation`, `SM/Recovery`, `SM/RecoveryEvent`, `SM/RecoveryAck`, `SM/RecoveryAckEvent`; PHM `PHM/<app_id>`, `PHM/<app_id>/health`, `PHM/Claim`, `PHM/ClaimEvent`, `PHM/ExecutionState`, `PHM/ExecutionStateEvent`, `PHM/Recovery`; and `UCM/UpdateRequest`.

#### Scenario: EM and SM control channels derive from the run id

- **WHEN** a `run-42` suite opens EM, SM, and UCM control channels
- **THEN** they use `Nexigen/run-42/EM/Health`, `Nexigen/run-42/EM/State/<app>`, `Nexigen/run-42/EM/StateCommand`, `Nexigen/run-42/EM/InitialRootStateTransitionResult`, `Nexigen/run-42/SM/TriggerIn`, `Nexigen/run-42/SM/Preparation`, `Nexigen/run-42/SM/RecoveryAck`, and `Nexigen/run-42/UCM/UpdateRequest`

#### Scenario: PHM control channels derive from the run id

- **WHEN** a `run-42` suite opens PHM checkpoint, health, claim, lifecycle, and recovery channels
- **THEN** they use `Nexigen/run-42/PHM/<app_id>`, `Nexigen/run-42/PHM/<app_id>/health`, `Nexigen/run-42/PHM/Claim`, `Nexigen/run-42/PHM/ClaimEvent`, `Nexigen/run-42/PHM/ExecutionState`, `Nexigen/run-42/PHM/ExecutionStateEvent`, and `Nexigen/run-42/PHM/Recovery`

### Requirement: Suite mode has no unscoped fallbacks

With an active suite scope, no suite component SHALL subscribe to, publish on, open, probe, or fall back to legacy or default unscoped names such as `Nexigen/SM/TriggerIn`, `Nexigen/EM/State/<app>`, `Nexigen/PHM/<name>`, `Nexigen/Log/nexigen`, `Nexigen/Metrics/nexigen`, `Nexigen/Tracing/nexigen`, or `Nexigen/RecorderStatus*`. Missing scoped peers SHALL remain absent or time out; no global fallback or compatibility alias SHALL be created in suite mode.

#### Scenario: Missing scoped peer does not open a legacy name

- **WHEN** the scoped `Nexigen/run-42/SM/TriggerIn` service is absent during suite startup or lookup
- **THEN** the component reports absence or times out without creating or probing `Nexigen/SM/TriggerIn`

#### Scenario: Recorder status never falls back to unscoped

- **WHEN** a `run-42` suite recorder or its consumer opens the heartbeat channel
- **THEN** it opens only `Nexigen/run-42/RecorderStatus` and `Nexigen/run-42/RecorderStatusEvent`, not `Nexigen/RecorderStatus`

#### Scenario: Suite emits nothing on legacy names

- **WHEN** the suite runs its normal control and telemetry paths
- **THEN** no suite component publishes, subscribes, or creates a service outside `Nexigen/run-42/`

### Requirement: Standalone tools may use explicit unscoped service names

A tool or process with no suite run scope (no manifest-derived run id and no non-empty `NEXIGEN_RUN_ID`) SHALL be able to keep explicit or default unscoped service names as configured. Such standalone behavior SHALL NOT weaken suite validation: if a run scope is present, every rule of the suite contract applies, and the component SHALL NOT silently downgrade to standalone mode.

#### Scenario: Standalone explicit service name is accepted

- **WHEN** a standalone tool without a suite run id is configured with `Nexigen/Test/ToolService`
- **THEN** it opens that explicit name unchanged

#### Scenario: Standalone default unscoped names are preserved

- **WHEN** a standalone recorder or telemetry tool runs without a suite run id
- **THEN** it keeps its existing configured default unscoped service names

#### Scenario: Implicit suite process cannot downgrade

- **WHEN** a component starts with a non-empty but invalid `NEXIGEN_RUN_ID`
- **THEN** it fails startup instead of treating itself as standalone

### Requirement: RunScope provides diagnostics and non-throwing serialization

`RunScope` SHALL provide a cold-path `to_string() const` member plus a free `to_string(const RunScope&)` helper, a `std::formatter<RunScope>` specialization rendering the member text, and ADL `to_json`/`from_json` operating under `JSON_NOEXCEPTION=1`. JSON round-trip SHALL preserve the run id and prefix; hostile or wrong-typed JSON SHALL leave the destination unchanged.

#### Scenario: Diagnostics and formatter agree

- **WHEN** `to_string()`, the free `to_string`, and `std::format("{}", scope)` are applied to a populated `RunScope`
- **THEN** all render the run id and prefix and the formatter output equals the member output

#### Scenario: JSON round-trips the scope

- **WHEN** a populated `RunScope` passes through `to_json` then `from_json`
- **THEN** its run id and prefix equal the original values

#### Scenario: Hostile JSON leaves the scope unchanged

- **WHEN** `from_json` receives an array, a missing run id, an empty run id, an unsafe run id, or a wrong-typed field without exceptions
- **THEN** the destination keeps its previous value and no exception escapes

### Requirement: Run-scope resolution is cold path only

Run-id validation, override validation, stream-path parsing, and channel-name derivation SHALL run during configuration loading or component startup, not on message, tick, or producer hot paths. Runtime code SHALL use precomputed names or transport handles; validating, formatting, or allocating a channel name on a hot path SHALL NOT occur.

#### Scenario: Startup resolves names once

- **WHEN** a suite component validates its scope and derives channel names
- **THEN** resolution occurs before transport endpoints open and before the run loop starts

#### Scenario: Hot path allocation trap sees no scope strings

- **WHEN** producer and tick loops run with allocation tracking armed after startup
- **THEN** no run-scope validation, stream-path parsing, or channel-name allocation occurs

#### Scenario: Hot path timing is unchanged

- **WHEN** producer and control-loop latency benchmarks run before and after the change
- **THEN** added latency is `0 ns` within the existing measurement noise and no new locks or atomics are present
