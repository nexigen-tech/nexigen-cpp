# Proposal

## Why

The tracing P1 hardening (location interning, bounded views, console escaping, Iceoryx2 startup/accounting, daemon startup rollback, Chrome restart ordering) left several newly reachable error and boundary branches without regression tests. A future cleanup could silently reintroduce the same failures, and the tracing-only coverage run still shows the lowest coverage in `trace_daemon_session.hpp`, `trace_dump.hpp`, Chrome, and Console.

This change is test-only: it closes those branch gaps without changing production behavior, public APIs, or wire formats.

## What Changes

- Add console escaping cases for quotes, backslashes, tabs, carriage returns, C0 control bytes, and DEL, plus verification that escaping still produces exactly one output line.
- Add a Chrome header-write failure case (for example `/dev/full`) that asserts `start()` returns `SystemError` and leaves no leaked descriptor.
- Add Iceoryx2 startup failure cases for invalid service syntax and the companion `<service>Event` path, and assert frame/header sequence plus disjoint `published()/dropped()` accounting on the existing overflow scenario.
- Add TraceDaemon startup failure cases for an unusable dump directory and invalid port/event names, asserting the session is not started and the ring is released.
- Add direct `wait_and_process()` before `start()` coverage (`NotInitialized`).
- Extend the tracing test runner/filter so all `nexigen_trace*` suites are exercised together.

No production code, public API, serialization format, or latency behavior changes.

## Capabilities

### New Capabilities

None — this is a tests-only change; `skip_specs: true` is set in `.openspec.yaml`.

### Modified Capabilities

None.

## Impact

- **Code:** tests under `tests/tracing/` only; no `include/` or `src/` changes expected.
- **Build / coverage:** additional cases in the existing tracing executables; no new dependencies.
- **Performance / latency / allocation:** zero production impact. Test execution grows by a few short cold-path cases; the existing Debug/Release/TSan/ASan tracing suites remain the gate.
- **APIs / wire formats:** unchanged.
