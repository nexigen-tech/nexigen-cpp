# Design

## Context

See proposal.md. `FileLoggerConfig::apply_to` resets `out`, the other two merge.
Callers: `file_policy.hpp` and `exec` pass a fresh `FileLoggerConfig{}`; the
iceoryx2 policy sets `app_id` before `apply_to`.

## Goals / Non-Goals

**Goals:**

- One uniform `apply_to` contract: fill the mapped fields, preserve the rest.

**Non-Goals:**

- No change to which fields each mapper sets.
- No change to `map_settings`, the loggers, or the exec layer.

## Decisions

### D1 — Remove the reset, adopt merge

Delete `out = FileLoggerConfig{};` from `FileLoggerConfig::apply_to`. The mapper
then overwrites only `base_dir`, `max_file_size_bytes`, `worker_thread`,
`initial_level`, `worker_poll_interval_us` and `spam_protection`, leaving any
caller-set `app_name`/`file_name`/`throttle`/`rotation` intact — matching the
iceoryx2 mapper's documented "preserve identity" contract.

Alternatives considered:

- Add a reset to console/iceoryx2 — rejected: it would wipe the iceoryx2 policy's
  pre-set `app_id`.
- A separate "reset + fill" helper — rejected: the merge contract is strictly
  simpler and already the majority behavior.

### D2 — Safe because no caller pre-populates FileLoggerConfig

Verified callers (`file_policy.hpp`, `exec::make_execution_manager_logger_config`,
`FileLogger::initialize`) all construct a default `FileLoggerConfig{}` immediately
before `apply_to`, so removing the reset changes no observable result.

## Risks / Trade-offs

- **A future caller relying on the reset** → none today; merge is the more
  permissive and documented contract.

## Migration Plan

None — one-line removal. Rollback is a revert.
