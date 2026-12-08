# Proposal

## Why

The coverage gate is red: the `app` module measures 87.7 % against a 87.9 %
floor (a ~3-line shortfall), the only failing gate in the COM coverage run.
The uncovered lines are genuine error and edge paths — unreadable-file failure,
malformed-JSON diagnostics, command-line edge cases, and trailing-slash
trimming — that no test exercises. Covering them clears the gate and adds real
error-path protection, not coverage padding.

## What Changes

- Add unit tests in `tests/app/` covering the currently-unexecuted `app`
  branches:
  - `app_settings`: the `FileRead::Failed` → `SystemError` path and the default
    `background_cpus` when the key is absent.
  - `command_line`: the `--app-name` value kind and the malformed-JSON
    diagnostic paths (non-string fields, unparsable error code, non-string
    message).
  - `supervision_settings`: the "expected a JSON object" and "document is not a
    JSON object" diagnostics, and `to_string`/`to_json` with multiple
    diagnostics (the `"; "` separator path).
  - `telemetry_layout`: the trailing-`/` trimming in `instance_dir`.
- No production code changes and no breaking changes.

## Capabilities

None. This is a pure test-addition change with no spec-level behavior change;
`.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Code**: tests only, in `tests/app/*_test.cpp` (and a new
  `supervision_settings_test.cpp` if the existing files do not fit).
- **Coverage**: `app` module 87.7 % → ~89 %, giving headroom above the 87.9 %
  floor instead of sitting on the edge.
- **Performance / latency / allocation**: none — tests only, no hot-path or
  production code touched.
- **Dependencies**: none added.
