# Spec Delta

## MODIFIED Requirements

### Requirement: Daemon reports storage failures

The daemon SHALL report open, write, rename and `fsync` failures with a
`nexigen-logd: storage: ...` diagnostic on stderr, including the affected path
and the errno text. It SHALL increment a storage-error counter and continue
draining frames rather than silently discarding them or aborting. A zero-byte
write SHALL be treated as a failure. Repeated failures for the same path may be
reported once per path to avoid flooding stderr.

After the final flush and close, graceful shutdown SHALL return a non-zero exit
status when the storage-error counter is non-zero and zero when it is zero. The
final `stopped (storage_errors=..., skipped_lines=...)` summary SHALL still report
both counters.

#### Scenario: Unwritable output path is visible

- **WHEN** the configured output directory cannot be created or opened
- **THEN** the daemon prints a storage diagnostic naming the path and does not
  crash or silently continue as if writes succeeded

#### Scenario: Write failure is not silent

- **WHEN** a write to the active file fails
- **THEN** a storage diagnostic is emitted, the error counter advances, and the
  daemon keeps draining subsequent frames

#### Scenario: Storage failure makes graceful shutdown non-zero

- **WHEN** at least one storage failure occurred and the daemon stops through its
  graceful SIGTERM path
- **THEN** the final summary reports the non-zero storage-error counter and the
  process exits with a non-zero status

#### Scenario: Clean shutdown remains zero

- **WHEN** no storage failure occurred and the daemon stops through its graceful
  SIGTERM path
- **THEN** the process exits with status 0

#### Scenario: Skipped lines alone keep the clean status

- **WHEN** the only loss is one or more skipped oversized lines and the
  storage-error counter is zero
- **THEN** the summary reports the skipped lines and the process exits with
  status 0
