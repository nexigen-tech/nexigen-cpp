# Design

## Context

`app` floor is 87.9 % (set in ADR 0010, unchanged since). The current COM
coverage run measures 87.7 % (1534/1749). Production code under `src/app/` and
`include/nexigen/app/` has not changed since the floor was set; the shortfall is
25 unexecuted lines in the five `src/app/*.cpp` files plus header-only paths,
all error/edge branches. See proposal.md for motivation.

## Goals / Non-Goals

**Goals:**

- Cover the deterministic `src/app/*.cpp` error/edge branches so `app` clears
  its 87.9 % floor with headroom (~89 %), robust to run-to-run variance.
- Add tests that assert real behavior (error codes, diagnostics, formatting),
  not just line execution.

**Non-Goals:**

- Do not change the `app` floor, the ratchet, or production code.
- Do not chase the 94.5 % dated target or header-only coverage in this change.

## Decisions

### D1 — Target the `.cpp` error paths, not the headers

The 25 uncovered `.cpp` lines are deterministic, behavior-bearing branches;
the remaining ~190 uncovered lines are header/template paths that are harder to
pin and less valuable per test. Covering the 25 `.cpp` lines moves `app` to
~89 %, enough headroom above the floor.

- *Alternative*: also cover header paths — larger, lower-value effort; deferred.

### D2 — Test in the existing `tests/app/` binaries

Add assertions to the existing test files that already cover each source, and
create `supervision_settings_test.cpp` only if the existing
`supervision_channels_test.cpp` is not a natural home:

- `app_settings` → `tests/app/app_settings_test.cpp`
- `command_line` → `tests/app/command_line_test.cpp`
- `supervision_settings` → `tests/app/supervision_channels_test.cpp`
- `telemetry_layout` → `tests/app/telemetry_layout_test.cpp`

- *Alternative*: a single new error-path test file — splits ownership from the
  existing per-file layout; rejected.

### D3 — Trigger `FileRead::Failed` without relying on permissions

`read_text_file` distinguishes `Absent` from `Failed`. Running as root can make
a `chmod 000` file still readable, so the test must produce `Failed` without
privilege-dependent behavior (for example, a path that is a directory, or a
direct call through the `settings_io` layer if a stable trigger exists).

## Risks / Trade-offs

- [`FileRead::Failed` is hard to trigger portably as root] → use a
  non-privilege-dependent trigger (directory path) or unit-test the
  `settings_io` boundary directly; verify the exact behavior in the existing
  `app_settings_test.cpp` before finalizing.
- [Floor sits on a variance edge] → aim for ~89 % (not just 87.9 %) so a small
  measurement shift cannot re-trip the gate.

## Open Questions

None that would change the task breakdown; the exact `FileRead::Failed` trigger
is resolved at implementation (D3) without affecting scope.
