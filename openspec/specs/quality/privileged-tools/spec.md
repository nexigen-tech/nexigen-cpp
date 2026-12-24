# quality/privileged-tools Specification

## Purpose
Defines the privileged-tool boundary contract: a strict registry, opt-in OFF CMake option, exact capability matching, read-only production token policy, packaging/header isolation, security tests and accepted ADR enforced by a deterministic gate.

## Requirements

### Requirement: Privileged tools are registered, opt-in, read-only and capability-matched

Privileged tools SHALL be registered in `cmake/privileged-tools.tsv` and checked by `cmake/check_privileged_tools.py`. Each row SHALL name an existing `tools/<tool>` directory, an opt-in CMake option defaulting to OFF, the exact requested `CAP_*` set, `read_only=true`, and an accepted ADR mentioning `privileged-tools`. Unregistered capability users, capability drift, installed headers, control/actuation syscalls, missing security tests and stale rows SHALL fail the gate.

#### Scenario: Unregistered privileged tool fails

- **WHEN** a production source under `tools/` references a `CAP_*` privilege token and its tool directory has no row in `cmake/privileged-tools.tsv`
- **THEN** the privileged-tools gate exits non-zero naming the tool directory and token

#### Scenario: Capability drift fails

- **WHEN** a registered privileged tool's production sources reference a `CAP_*` token absent from its registry row
- **THEN** the privileged-tools gate exits non-zero naming the tool and the unexpected capability

#### Scenario: Opt-in option must default OFF

- **WHEN** a registry row names a CMake option that is missing or defaults to ON
- **THEN** the privileged-tools gate exits non-zero naming the tool and option

#### Scenario: Installed headers are forbidden

- **WHEN** a privileged tool's CMake files install headers, a directory, or a `FILE_SET HEADERS`, or list a library header set in its tool directory
- **THEN** the privileged-tools gate exits non-zero naming the tool and offending install/header declaration

#### Scenario: Read-only mutation is rejected

- **WHEN** a privileged tool's production sources contain a banned control/actuation token such as `cgroup.procs`, `kprobe_events`, `sysctl(`, `mount(`, `unmount(`, `reboot(`, `kexec_load`, `setns(` or `unshare(`
- **THEN** the privileged-tools gate exits non-zero naming the tool and token

#### Scenario: ADR and security tests are required

- **WHEN** a registered privileged tool has no tests directory or `add_test`, or its ADR is missing or does not mention `privileged-tools` and the tool path
- **THEN** the privileged-tools gate exits non-zero naming the tool and missing requirement

#### Scenario: Stale registry row fails

- **WHEN** a `cmake/privileged-tools.tsv` row names a missing tool directory, is duplicated, malformed, sets `read_only` to anything other than `true`, or lists an unknown capability
- **THEN** the privileged-tools gate exits non-zero naming the row and problem

#### Scenario: Valid privileged tool passes

- **WHEN** a registered read-only opt-in privileged tool matches its capability set, installs no headers, has no banned control token, and has tests plus an accepted ADR
- **THEN** the privileged-tools gate exits zero and reports the registered tool count
