# Spec Delta

## MODIFIED Requirements

### Requirement: Child environment and CPU affinity are configurable

The launch contract accepts per-child environment, `CpuSet`, name `--app-name` and
identifier `--app-id` in argv. Environment and affinity apply after inherited reset and
before `exec`; out-of-range/duplicate CPU indices SHALL be rejected with
`InvalidArgument` before `fork`. Identity variables SHALL override caller environment;
name/identifier use argv, not `NEXIGEN_APP_NAME`/`NEXIGEN_APP_ID`. ExecutionManager
SHALL NOT select scheduler policy or priority.

#### Scenario: Environment entries are visible to the child

- **WHEN** the caller supplies environment entries at launch
- **THEN** the child observes those names and values in its environment

#### Scenario: ExecutionManager identity takes precedence

- **WHEN** a caller-supplied entry uses a `NEXIGEN_*` identity name
- **THEN** the child observes the value assigned by the execution_manager

#### Scenario: Application name is passed via argv

- **WHEN** the execution_manager launches a child with a resolved application name
- **THEN** the child's argv contains `--app-name <name>` and its environment does not contain
  `NEXIGEN_APP_NAME`

#### Scenario: Application identifier is passed via argv

- **WHEN** the execution_manager launches a child with a resolved identifier
- **THEN** the child's argv contains `--app-id <id>` and its environment does not contain
  `NEXIGEN_APP_ID`

#### Scenario: CPU affinity restricts the child

- **WHEN** the caller supplies a non-empty CPU set
- **THEN** the child's allowed CPU set equals that set

#### Scenario: CPUs above 63 reach the child unchanged

- **WHEN** a valid set contains a permitted CPU above 63
- **THEN** that CPU is included in the pre-`exec` affinity without conversion to a uint64 mask

#### Scenario: Invalid CPU index is rejected before fork

- **WHEN** the CPU set contains an index outside the online set, a duplicate, or an unrepresentable index
- **THEN** the launch returns `InvalidArgument` without creating a child process

#### Scenario: Empty CPU set retains existing reset behavior

- **WHEN** no application CPU set is supplied
- **THEN** the child receives the execution_manager's normal full online-CPU reset rather than inheriting the execution_manager control pin

### Requirement: Dependency-ordered startup

Applications SHALL declare dependencies naming a process and required state
(`Running`/`Terminated`). Dependency and dependent SHALL share a Function Group State;
out-of-state, mutual or cyclic dependencies SHALL be rejected at manifest validation.
Suite supervisor and `nexigen-em` SHALL start after every dependency reaches its
required state and terminate in reverse dependency order. For a time-base daemon
dependency, the dependent SHALL start only when it is `Running` and the base is `Ready`.

#### Scenario: Dependent waits for its dependency

- **WHEN** application B declares application A as a dependency and A has not reported `Running`
- **THEN** the EM does not start B until A's running notification arrives

#### Scenario: Dependent waits for Terminated

- **WHEN** application D depends on self-terminating C reaching `Terminated`
- **THEN** the EM starts D only after C is reaped

#### Scenario: Termination follows reverse order

- **WHEN** B depends on A reaching `Running` and both are leaving the requested state
- **THEN** the EM terminates B before A

#### Scenario: Cross-state dependency is rejected

- **WHEN** a process in `ADAS:Driving` declares a dependency on a process configured only for `ADAS:Fallback`
- **THEN** manifest validation rejects the configuration

#### Scenario: Mutual dependency is rejected

- **WHEN** A depends on B and B depends on A
- **THEN** manifest validation rejects the cycle

#### Scenario: Missing dependency fails startup

- **WHEN** a dependency never reports `Running` within its startup timeout
- **THEN** the EM fails the dependent's startup with a visible error

#### Scenario: Time-base dependency waits for readiness

- **WHEN** the time-base daemon is `Running` but the published base is not `Ready`
- **THEN** the dependent does not start until the base reports `Ready` or the startup timeout expires
