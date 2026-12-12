# Proposal

## Why

`canopen-decoders` (ADR 0028) moved the decoding stack out of `canview` into
`nexigen::canopen::decode` precisely so that a non-GUI tool could use it. Nothing does yet:
`nexigen-canmon` still prints raw frames only.

Current `canmon` is 192 lines: it opens a `CanClient`, filters frames, and prints
`CanMessage::to_string()` or its JSON, plus channel status. A user monitoring a CANopen bus
sees `[can0] CanMessage(id=0x181, ...)` and has to decode PDO/SDO/NMT/EMCY by hand — while the
project already has `CanOpenDecoder`, `CanOpenRegistry` (128 bindings) and `EdsLibrary`, all
tested headless since the last change.

This also leaves the reuse claim of ADR 0028 unproven: the layer's tests pass, but no
production consumer exists. A CLI consumer is the cheapest honest proof and the most useful
one for the people who operate the bus.

## What Changes

- Add two options to the CAN tool parser, enabled only for `canmon`:
  - `--decode` — decode frames for bound nodes instead of printing them raw;
  - `--eds <channel>:<node>:<path>` — bind a node to an EDS file; repeatable, the same syntax
    `canview` already uses.
- `canmon` builds a `CanOpenRegistry` and a `CanOpenDecoder` at startup:
  - a malformed binding, an unreadable or unparsable EDS, or more bindings than the registry's
    128 slots fail fast with exit code 1 and a message naming the binding, before the bus is
    opened;
  - `--decode` without `--eds` is a usage error;
  - `--eds` without `--decode` is a usage error (an EDS binding with no decoding is a mistake,
    not a no-op).
- Decode in the live loop:
  - filters run first, exactly as today (channel, id, kind, origin, errors-only);
  - a frame whose `(channel, node)` is bound prints one decoded record — text
    (`[can0] <CoDecoded::to_string()> signals: <name>=<value>, ...`) or JSON
    (`CoDecoded::to_json` plus a `channel` field);
  - a frame from an unbound node prints exactly the raw line it prints today, so a monitor
    never silently loses traffic.
- `canmon` links `nexigen_canopen_decode` and no viewer target.
- Extend the CLI contract test and the virtual-bus smoke test with decode cases and a fixture
  EDS; record the option and the output shape in the tool docs and an ADR.

Not in this change: EDS auto-discovery, a replay/file mode, decoding in the other CAN tools,
and any change to the decoder itself.

## Capabilities

### New Capabilities

- `canopen/decode-cli`: the monitor's decode mode — the options, startup validation, the
  output shape in text and JSON, the fallback to raw frames, and the rule that the mode needs
  no GUI.

### Modified Capabilities

None. `canopen/decoders` (the library layer) and the CAN tool CLI contract keep their
requirements; this change adds a consumer.

## Impact

- **Performance / latency / memory:** none on the bus path. Decoding runs on the monitor's
  display thread over frames that were already being formatted; the decoder's monitor and
  registry are fixed-size (128 bindings) and allocated at startup. A frame with no binding
  costs one lookup and takes the existing path.
- **Compile time:** `canmon` gains one include tree (the decode layer) and one link edge.
- **Observability:** the monitor's existing status and loss reporting is unchanged. Decode
  failures are reported through the existing diagnostic channel, not a new one.
- **APIs:** two CLI options on `canmon`; the other CAN tools reject them with the existing
  usage error. No library API change.
- **Code:** `tools/nexigen-canmon/main.cpp`, `include/nexigen/hw/can/can_tool_options.hpp`
  (two fields and a capability flag in the parser), `src/hw/can/can_tool_options.cpp`,
  `tools/CMakeLists.txt` (link edge), `tests/tools/can_tool_cli_test.sh`,
  `tests/hw/can/can_virtual_e2e.sh` or a new decode smoke, a fixture EDS under
  `tests/hw/can/fixtures/`.
- **Docs:** ADR (next free number), the CAN tool usage string, `docs/agents/` if the tool
  recipe needs the rule, `CHANGELOG.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`.

## Measured effect

- One command turns a raw monitor into a protocol monitor: `canmon --decode --eds can0:5:node5.eds`
  prints decoded SDO/PDO/NMT/EMCY records for node 5 and raw frames for everything else.
- ADR 0028's reuse claim gets a production consumer: `canmon` links the decode target and no
  viewer code.
