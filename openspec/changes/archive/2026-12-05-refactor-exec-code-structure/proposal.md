# Proposal

## Why

The Execution Manager (`nexigen::exec` + `tools/nexigen-em`/`nexigen-exec`) is a cleanly layered cold-path module with the complexity gate green (zero functions above 15), but it carries two small, mechanical tails: seven identical enum-serialization `.cpp` files that each just delegate to `core::mandate::enum_to_json`/`enum_from_json`, and ten production functions sitting at 13–15 CCN (four at the hard limit). Both are cheap, safe, behavior-preserving cleanups that lower the module's maintenance surface before any deeper decomposition.

## What Changes

- Collapse the seven enum-serialization `.cpp` files (`app_state`, `process_state`, `process_type`, `state_result`, `suite_state`, `terminated_by`, `impact_on_app_suite_operability`) into header-inline `to_json`/`from_json`, mirroring `app/stop_reason.hpp`.
- Decompose every production function at CCN 14–15 down to <= 12 (no allowlist needed); functions at 13 are split where the split is free.
- No behavior change: identical JSON output, CLI output, and serialization results.

## Capabilities

None. This is a pure internal refactor with no spec-level behavior change; the change opts out of specs (`skip_specs: true`). The serialization and complexity discipline is already specified by the project-wide mandates and `quality/code-structure`.

## Impact

- **Code**: `src/exec/` (`*_state.cpp`, `execution_manager.cpp`, `suite_manifest.cpp`, `machine_manifest.cpp`, `state_client.cpp`, `manifest_accessor.cpp`, `control_host_com.cpp`), `include/nexigen/exec/` (the seven enum headers), `tools/nexigen-em/smoke_test.cpp`. No public API change.
- **API**: none — the ADL `to_json`/`from_json` functions move from `.cpp` to `inline` in their headers, but their signatures and names are unchanged; callers are unaffected.
- **Performance / latency / memory**: no change. Serialization and validation are cold-path; moving `to_json`/`from_json` inline does not change any hot path, allocation, or lock. The decomposition only relocates cold-path control flow.
- **Tests**: existing test names and expected JSON/CLI outputs unchanged; the complexity gate (`check_complexity.py --threshold 15`) and CTest suite verify the result.
