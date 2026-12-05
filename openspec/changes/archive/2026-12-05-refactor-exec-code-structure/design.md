# Design

## Context

The Execution Manager is a cold-path control-plane module (fork/exec + JSON I/O on the control thread). It is not a gross-duplication case: `SuiteSupervisor` delegates launch through `ControlHost` rather than re-implementing fork/exec, and the complexity gate is green (0 functions > 15). What remains is the recipe's "tail effect" (10 production functions at 13–15 CCN) plus seven mechanical enum-serialization `.cpp` files. See `proposal.md` for motivation and `docs/agents/monitor-tool-recipe.md` for the discipline.

## Goals / Non-Goals

**Goals:**

- Remove the seven enum-serialization `.cpp` files by making `to_json`/`from_json` header-inline.
- Bring every production function at 14–15 CCN to <= 12; split 13s where free.
- Identical behavior: JSON output, CLI output, and serialization results byte-for-byte unchanged.

**Non-Goals:**

- No deeper decomposition of the large TUs (`suite_manifest`, `execution_manager`, `suite_supervisor`) — that is a later change.
- No `nexigen-exec` CLI subcommand-table refactor — later.
- No new concurrent/atomic state and no hot-path change.

## Decisions

### D1 — Header-inline the enum serializers, mirroring `app/stop_reason.hpp`

The seven files each contain only `to_json`/`from_json` delegating to `core::mandate::enum_to_json`/`enum_from_json`. Move these to `inline` definitions in the corresponding `include/nexigen/exec/*.hpp` (alongside the existing `EnumTraits` table), delete the `.cpp`, and drop them from `src/exec/` CMake sources. This matches how `nexigen::app::StopReason` already ships its ADL serialization, and keeps the seven enums buildable without a compiled TU.

### D2 — Function inventory & budget (the contract)

Current CCN measured 2026-12-05. `Cur -> Target`.

| Function (file:line) | Cur | Target | Approach |
|---|---|---|---|
| `ExecutionManager::start` (execution_manager.cpp:989) | 15 | 12 | split validation / layout / launch phases |
| `launch_application_child` (execution_manager.cpp:504) | 15 | 12 | extract setup / exec phases |
| `suite_manifest::from_json` (suite_manifest.cpp:283) | 15 | 12 | per-section `read_*` helpers |
| `validate_resource_groups` (suite_manifest.cpp:765) | 15 | 12 | per-rule `check_*` helpers |
| `resolve_start_layout` (execution_manager.cpp:352) | 14 | 12 | extract path/normalization helpers |
| `resolve_stop_state` (execution_manager.cpp:712) | 14 | 12 | split by state kind |
| `MachineManifest::validate` (machine_manifest.cpp:132) | 14 | 12 | per-entry `check_*` helpers |
| `StateClient::advance_transition` (state_client.cpp:408) | 14 | 12 | split phases |
| `decode_entities` (manifest_accessor.cpp:48) | 14 | 12 | split per entity kind |
| `ComControlHost::ComControlHost` (control_host_com.cpp:62) | 14 | 12 | extract per-channel setup |

The test `main` in `tools/nexigen-em/smoke_test.cpp` (14 CCN) is out of scope for the production budget; it is noted but not split in this change.

### D3 — Order: serialization first, then CCN by file locality

1. Collapse the seven serialization files (independent, zero-risk, unblocks clean CMake diff).
2. Decompose `execution_manager.cpp` (4 functions) — the largest cluster.
3. Decompose `suite_manifest.cpp` + `machine_manifest.cpp` (manifest cluster).
4. Decompose `state_client.cpp`, `manifest_accessor.cpp`, `control_host_com.cpp` (the rest).

Each split is verified by `check_complexity.py --threshold 15` (0 breaches) and the CTest suite before the next.

### D4 — No new concurrent or atomic state

This change is structural only. `ExecutionManager`/`StateClient` keep their existing threading and file-I/O model unchanged; no `alignas(64)` cell, shard sizing, or `std::memory_order` choice is introduced or modified.

## Risks / Trade-offs

- [Inline-serialization ODR] Moving `to_json`/`from_json` to headers could collide if two TUs each define them non-`inline`. -> Mitigation: mark both `inline`; the existing `app/stop_reason.hpp` precedent already compiles cleanly across the tree.
- [Behavioral drift in from_json] Splitting `suite_manifest::from_json` can reorder per-field reads. -> Mitigation: keep read order identical; the manifest round-trip tests assert exact equality.
- [Launch-path regression] `ExecutionManager::start` at 15 splits the fork/exec handshake. -> Mitigation: keep the `O_CLOEXEC` fd / status-byte handshake byte-identical; the exec e2e and smoke tests cover it.
- [Understatement] The 13-CCN functions are left unsplit unless free, so the module still has headroom. -> Trade-off: accepted; the binding target is 14–15 -> <= 12, not a uniform <= 12.
