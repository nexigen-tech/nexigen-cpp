# Spec Delta

## MODIFIED Requirements

### Requirement: Manifest configures execution_manager thread affinity

The manifest MAY carry a canonical `execution_manager_control_thread` spec and
legacy `execution_manager_control_cpus` lists. The execution_manager SHALL apply
the control spec on its CLI/suite-supervisor calling thread before the control
loop. The execution_manager logger worker SHALL take its placement from the suite
`background_cpu_affinity` pool, not from `execution_manager_logger_thread` or the
suite logging worker settings; the logger spec remains parseable for manifest
compatibility but no longer selects worker placement. Canonical control specs
SHALL take precedence over legacy control lists. Empty CPU sets and an empty
background pool mean no affinity request. Application processes and per-instance
supervisors MUST NOT inherit an execution_manager control pin, and a child
without explicit `cpus` SHALL retain the existing full-online-CPU reset behavior.
ExecutionManager SHALL only apply supplied values, never calculate an RT schedule.

#### Scenario: Control thread is pinned

- **WHEN** `execution_manager_control_thread` supplies a name, CPUs, and scheduler
  attributes
- **THEN** the CLI or suite-supervisor control thread applies them before its
  control loop

#### Scenario: Logger worker is pinned

- **WHEN** the manifest supplies a suite `background_cpu_affinity`
- **THEN** the execution_manager FileLogger worker applies that CPU set before
  writing and requests no scheduler policy or priority

#### Scenario: Logger falls back to global affinity

- **WHEN** no suite background pool and no execution_manager logger placement is
  supplied
- **THEN** the logger worker keeps inherited placement and logging settings do
  not pin it

#### Scenario: Applications keep their own affinity

- **WHEN** a supervised application has no explicit `cpus` and the
  execution_manager control thread is pinned
- **THEN** the application receives the normal full online-CPU reset rather than
  the execution_manager's pin

#### Scenario: Empty lists mean no pinning

- **WHEN** the control spec has an empty CPU set and the suite background pool is
  empty
- **THEN** the control thread and logger worker retain inherited placement

### Requirement: Suite metadata preserves execution_manager affinity

`suite.json` SHALL record the canonical execution_manager control and logger
thread specs and the suite `background_cpu_affinity` pool so `--suite-dir` can
apply the same configuration without the manifest. The logger spec SHALL remain a
compatibility record; `--suite-dir` SHALL use the recorded background pool for the
logger worker. It SHALL continue reading legacy recorded CPU lists as
compatibility inputs. The specs SHALL follow the project's `to_string`,
formatter, and non-throwing JSON round-trip mandates through their containing
metadata.

#### Scenario: Suite directory reproduces affinity

- **WHEN** `--suite-dir` reads a `suite.json` with a named execution_manager
  control spec on CPUs above 63 and a background pool
- **THEN** the CLI applies the recorded control spec and the logger uses the
  recorded background pool

#### Scenario: Legacy suite metadata remains readable

- **WHEN** an older `suite.json` contains only `execution_manager_control_cpus`
  and `execution_manager_logger_cpus`
- **THEN** those lists are normalized into best-effort thread specs and the
  logger worker keeps inherited placement

#### Scenario: Missing execution_manager lists mean no pinning

- **WHEN** recorded suite metadata has no execution_manager thread configuration
  and no background pool
- **THEN** `--suite-dir` leaves both threads with inherited attributes

### Requirement: Affinity failures are non-fatal warnings

Under the default `BestEffort` mode, an out-of-range CPU index, duplicate entry,
scheduler rejection, or kernel affinity rejection for the execution_manager
control thread or its legacy affinity helpers SHALL produce a warning/startup
report and SHALL NOT stop supervision or change application affinity. The warning
SHALL report the actual per-attribute application outcome from the
`ThreadApplyReport` — which of name, affinity, and scheduler were requested,
applied, and failed, plus the first error — and SHALL NOT claim the thread is
"unpinned" or name an "invalid cpus" field when a non-CPU attribute failed or when
some attributes applied successfully. A failure explicitly configured as
`Required` SHALL instead abort execution_manager initialization before
applications launch; execution_manager MUST NOT silently continue with an
unapplied required RT configuration.

#### Scenario: Invalid control CPU is ignored

- **WHEN** best-effort control placement contains an index outside the online set
- **THEN** a warning is recorded, the control thread is not pinned, and the command proceeds

#### Scenario: Invalid logger CPU is ignored

- **WHEN** a best-effort suite background pool contains an index the logger cannot use
- **THEN** a warning is recorded and the logger runs without pinning

#### Scenario: Kernel rejection is ignored

- **WHEN** the kernel rejects requested best-effort affinity or scheduling
- **THEN** a warning/startup report identifies the failed attribute and the process continues with any applied attributes

#### Scenario: Scheduler rejection is reported by attribute

- **WHEN** a best-effort scheduler request is rejected while the CPU set and name are valid
- **THEN** the warning names the scheduler attribute (not "cpus") and the process continues

#### Scenario: Partial application is reported accurately

- **WHEN** name and affinity apply but the scheduler is rejected under `BestEffort`
- **THEN** the warning reports the applied name and affinity and the failed scheduler separately rather than stating the thread is unpinned

#### Scenario: Required control or logger failure aborts initialization

- **WHEN** a required execution_manager control attribute or legacy helper cannot be applied during suite start
- **THEN** initialization returns `SystemError` before applications launch and no non-RT fallback is presented as success

#### Scenario: Applications are not affected by a failed pin

- **WHEN** execution_manager pinning fails
- **THEN** applications still receive their configured or full CPU set

### Requirement: Suite logging settings supply operational fields

When merged logging settings are available from `<settings_path>/logging.json` or
the environment, the execution_manager SHALL map them through the shared
`apply_to` helper for `initial_log_level`, `worker_poll_interval_us` and
`spam_protection`. It SHALL then override the application name, base directory,
file name, scheduled rotation and effective level, and SHALL apply
`max_file_size_bytes` only when `max_file_size_set` is true; otherwise size
segmentation stays disabled. Logger placement SHALL NOT come from logging
settings: the execution_manager logger uses the suite background pool. It SHALL
NOT synthesize `FileLoggerConfig::throttle` from `spam_protection`. `loaded` SHALL
NOT gate any field. An invalid field SHALL keep its default while valid fields
still apply; each diagnostic and an unreadable file SHALL produce a warning and
SHALL NOT fail the command. Path, file name and scheduled rotation SHALL remain
execution_manager-specific.

#### Scenario: Operational fields are applied

- **WHEN** the settings file sets a debug level, a poll interval, a maximum size,
  and an anti-spam quota
- **THEN** execution_manager logging uses those values while still writing
  `execution_manager.jsonl` under the execution_manager path

#### Scenario: Legacy affinity remains readable

- **WHEN** the settings file supplies only `flush_cpu_affinity`
- **THEN** the document is read without failing and the value applies no logger
  placement; the suite background pool remains the only source

#### Scenario: Environment-only operational fields apply

- **WHEN** no settings file exists and `NEXIGEN_LOG_LEVEL` and
  `NEXIGEN_LOG_MAX_FILE_SIZE_BYTES` are set
- **THEN** the execution_manager applies the environment level and size while
  keeping its own path, file name, rotation and background pool

#### Scenario: Missing settings file keeps execution_manager defaults

- **WHEN** no logging settings file exists and no logging environment override is
  set
- **THEN** execution_manager logging uses the manifest level or `info`, the suite
  background pool for placement, no size limit, no synthesized throttle, and the
  default anti-spam policy

#### Scenario: Invalid settings file is non-fatal

- **WHEN** the settings file contains an invalid value next to valid ones
- **THEN** a warning is recorded, every valid field is used, the invalid field
  keeps its default, and the command and suite continue

#### Scenario: Anti-spam settings do not become a file throttle

- **WHEN** merged settings enable a `spam_protection` quota
- **THEN** the execution_manager logger carries that anti-spam policy and leaves
  `FileLoggerConfig::throttle` disabled

#### Scenario: ExecutionManager identity is not overridden by the file

- **WHEN** the manifest sets `execution_manager_name` and the settings file is
  read
- **THEN** `execution_manager.jsonl` carries the `execution_manager_name` value as
  its app field, unaffected by any logging setting
