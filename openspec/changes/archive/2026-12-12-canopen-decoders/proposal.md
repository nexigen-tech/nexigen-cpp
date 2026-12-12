# Proposal

## Why

`canview` carries the only CANopen decoding stack in the project, inside the GUI tool:
`tools/nexigen-canview/canopen/` is **23 files and 2 300 lines** that turn raw `CanMessage`
frames into decoded SDO, PDO, NMT and EMCY values, load EDS files, keep the node registry and
rebuild the COB-ID router. Nothing in it touches ImGui or the viewer state except one file:

| Group | Files | Lines | Needs the viewer? |
|---|---|---:|---|
| Frame decoders (`canopen_decoder`, `sdo_decoder`, `pdo_decoder`, `nmt_decoder`, `emcy_decoder`) | 10 | 1 040 | no |
| Decoded model and registry (`co_decoded`, `canopen_registry`, `router_bindings`, `co_runtime`) | 8 | 895 | no |
| EDS loading (`eds_library`) | 2 | 208 | no |
| Reindex pass over the viewer's record ring (`canopen_reindex`) | 2 | 155 | **yes** (`CanRecordRing`) |
| README | 1 | 2 | — |

The library `nexigen::canopen` already owns the primitives these decoders build on:
`EdsParser`, `EdsDictionary`, `PdoDecode`, `SdoAssembler`, `EmcyEvent`, `NmtCommandEvent`,
`HeartbeatEvent`, `CobIdRouter`. The decoders are the **composition layer** of those
primitives — and it sits in `tools/` where no CLI, daemon or test can use it without dragging a
viewer's model.

Consequences:

- `nexigen-canmon` (the CLI monitor) cannot show decoded SDO/PDO/EMCY; it prints raw frames.
- The decoding tests live under `tools/nexigen-canview/tests` and are built only when the
  viewer is enabled, so a headless build does not test the decode path at all.
- The canopen module's coverage score cannot see ~2 100 lines of its own domain logic, because
  those lines live in `tools/`.

This is the last place where domain logic sits in the wrong layer (the `viewer-common` change
deliberately stopped at generic viewer infrastructure and named this as the follow-up).

## What Changes

- Add a **decode target inside the canopen module**: `nexigen_canopen_decode`
  (alias `nexigen::canopen::decode`), headers under `include/nexigen/canopen/decode/`, units
  under `src/canopen/decode/`, namespace `nexigen::canopen::decode`. The module rank does not
  change: this is a secondary target of `canopen`, not a new module.
- Move the twenty files (1 040 + 895 + 208 = **2 143 lines**) verbatim and keep the viewer
  glue (`canopen_reindex`, `CanRecordRing`) where it is. The registry, the decoded model and
  the router rebuild become reusable.
- `canview` links `nexigen_canopen_decode` and includes the new headers; its `canopen/`
  directory keeps only the reindex pass.
- Move the decode tests to `tests/canopen/` so they build and run **without a GUI**, against
  fixtures, and count toward the canopen coverage floor.
- Record the rule and the layout in an ADR and in the architecture rules (a domain composition
  layer belongs to its module, not to a tool).
- Not in this change: teaching `canmon` to print decoded values (a follow-up that becomes
  cheap once the layer is shared), and any change to decoding behavior.

## Capabilities

### New Capabilities

- `canopen/decoders`: the decoded-frame model and the frame decoders are part of the canopen
  module, build without any GUI or tool dependency, are reusable by non-GUI tools, and keep
  their current output.

### Modified Capabilities

None.

## Impact

- **Performance / latency / memory:** none. The decoders are the same code; `canview` calls the
  same functions through a library boundary. Nothing here is on a telemetry hot path.
- **Compile time:** neutral for the viewer; a decode change now rebuilds one target and the
  tools that use it instead of the viewer's model library.
- **Observability:** none.
- **APIs:** new public headers and a new exported target in the `canopen` module. `canview`'s
  internal includes change; no installed consumer exists for the old paths (they were tool
  sources, never installed).
- **Code:** 20 files moved out of `tools/nexigen-canview/canopen/`, new
  `src/canopen/decode/CMakeLists.txt` and file sets, `tools/nexigen-canview/CMakeLists.txt`,
  the viewer's includes, `tests/canopen/`, `quality/ratchet.tsv` (canopen floor stays, coverage
  moves into the module's measured set).
- **Docs:** ADR (next free number), `docs/agents/architecture-rules.md`,
  `docs/architecture.md` (canopen module layout), `CHANGELOG.md`, `GLOSSARY.md` /
  `GLOSSARY_RUS.md`.

## Measured effect

- 2 143 lines of domain logic move from a GUI tool into the module that owns the domain.
- The decode path becomes testable headless (today its tests are built only with the viewer).
- A CLI or daemon can decode without linking `nexigen_canview_*` (today impossible).
- `canview/canopen/` shrinks from 23 files to 3 (reindex + README).
