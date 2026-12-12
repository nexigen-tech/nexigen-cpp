# ADR 0029 — `canmon` gains an opt-in CANopen decode mode

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `tools/nexigen-canmon/`, `include/nexigen/hw/can/`, `src/hw/can/`,
  `tools/CMakeLists.txt`, `tests/tools/`, `tests/hw/can/`, `CHANGELOG.md`,
  `quality/build-budget.tsv`, `docs/agents/monitor-tool-recipe.md`,
  `GLOSSARY.md`, `GLOSSARY_RUS.md`
- **Change:** `openspec/changes/canmon-decode`
- **Spec:** `openspec/specs/canopen/decode-cli/spec.md`
- **Gates:** `cmake/check_layering.py`, `cmake/check_link_graph.py`,
  `cmake/check_header_closure.py`, `cmake/check_public_surface.py`,
  `cmake/check_vocabulary.py`, `cmake/coverage_report.py`
  (`coverage.module tools`)

## Context

ADR 0028 moved the decoding stack out of `canview` into
`nexigen::canopen::decode` so a non-GUI tool could reuse it. No production
consumer exists yet: `nexigen-canmon` still prints raw frames only, so the reuse
claim is untested by the tree and an operator watching a CANopen bus has to
decode PDO/SDO/NMT/EMCY by hand.

## Baseline

Measured on 2026-12-12 against commit `e0b7f5b`.

| Fact | Measured |
|---|---|
| `canmon` size | `wc -l tools/nexigen-canmon/main.cpp` = 192 lines |
| Rendered output | `print_message` prints `CanMessage::to_string()` or its JSON; no CANopen service is decoded |
| Live decode entry | `CanOpenDecoder::decode(const CanMessage&, std::uint8_t map_epoch, std::uint64_t now_ns)` in `include/nexigen/canopen/decode/canopen_decoder.hpp` |
| Registry capacity | `CanOpenRegistry::capacity` = 128 bindings |
| EDS load | `EdsLibrary::load(const std::string&)` returns `EdsLoadResult` (`dictionary`, `failed`, `diagnostics`, cache flags) |
| Decode layer size | 2 194 lines across `include/nexigen/canopen/decode/` and `src/canopen/decode/` |
| Option ownership | `canrx`, `cantx`, `canmon`, `canvbus` share `can::parse_tool_options` and `can::can_tool_usage`; `canview` parses `--eds <ch>:<node>:<path>` itself in `tools/nexigen-canview/cli.cpp` |

## Decision

### D1. The options live in the shared parser behind a capability flag

`CanToolOptions` gains `bool decode` and `std::vector<EdsBinding> eds`, where
`EdsBinding` is a small public struct (`channel` name, `node`, `path`) in
`include/nexigen/hw/can/eds_binding.hpp`. `parse_tool_options` gains an
`allow_decode` parameter that defaults to `false`: `canmon` passes `true`; the
other three CAN tools do not see `--decode` or `--eds` at all and keep rejecting
them as unknown options.

The binding spelling is `<channel>:<node>:<path>`, the same spelling `canview`
already uses, so the two tools teach one syntax. The channel is a name here
because `canmon` addresses channels by name; `canview` uses its numeric channel
identity, but the value shape and the node range are identical.

The parser accepts `node` structurally (a number that fits 16 bits) and leaves
the `1..127` range to the monitor, so the two failures keep distinct messages.

### D2. Startup is fail-fast and happens before the bus opens

```
parse options -> check --decode/--eds pairing -> resolve channel names
  -> load each EDS (EdsLibrary::load) -> bind (CanOpenRegistry::bind)
  -> construct CanOpenDecoder(registry) -> rebuild()
  -> open the bus -> loop
```

Each failure exits 1 with a message that names the binding
(`canmon: --eds EdsBinding(channel=..., node=..., path='...'): <reason>`) and no
frame is printed. Covered failures: malformed value, unknown channel, node
outside `1..127`, unreadable file / EDS load failure, duplicate
`(channel, node)` (registry `Conflict`), and more bindings than the registry's
128 slots (`ResourceExhausted`). `--decode` without `--eds` and `--eds` without
`--decode` print the usage text and exit 1.

### D3. Live decode uses `decode()` after the filters

For each frame that passes `CanMonitorFilter`, the monitor calls
`decoder.decode(message, 0, now_ns)` with a steady-clock timestamp. Epoch `0` is
correct because the live monitor has no configuration history; `present()` is
the replay entry and would not advance NMT/heartbeat/SDO state.

Only `CanMessageKind::ClassicData` frames are shown to the decoder. The virtual
bus also delivers its own `BusIdle` heartbeats on COB-ID `0`, which would
otherwise be decoded as an empty NMT frame; keeping them on the raw path is part
of "never silently loses traffic".

Filters run first, so a filtered frame is never fed to the decoder. A user who
filters out NMT frames will see node states that lag reality: what is filtered is
what is seen. The usage text states this.

### D4. Output shapes

- text, decoded: `[<channel>] <CoDecoded::to_string()> signals: <name>=<value>, ...`
- text, unbound: unchanged `[<channel>] <CanMessage::to_string()>`
- JSON, decoded: `CoDecoded::to_json` object plus `"channel": "<name>"`
- JSON, unbound: unchanged `CanMessage` JSON

The `channel` field is added at the tool level because the library does not know
the tool's channel names. The rendering is a pure function,
`nexigen::tools::canmon::render(CoDecoded, channel, json)`, in
`tools/nexigen-canmon/decode_output.{hpp,cpp}`; the tool and its unit test both
use it.

"Decoded" means the decoder returned a routed result
(`CoDecodeStatus != Unavailable`). A frame whose node has no binding has no
route, keeps the raw rendering, and the monitor therefore loses no traffic.

### D5. The headless link edge is the reuse proof

`nexigen-canmon` links `nexigen_canopen_decode` and no viewer target. The
headless tree (`NEXIGEN_ENABLE_COM=ON`, `NEXIGEN_BUILD_CANVIEW=`, `..._LOGVIEW=`
and `..._VIDEOVIEW=` all `OFF`) builds the monitor; its link line contains
`nexigen_canopen_decode.a` and no `canview`, `logview`, `videoview`, ImGui, GLFW
or OpenGL library.

### D6. Tests

1. **Parser unit** (`tests/hw/can/can_tool_options_test.cpp`): capability
   gating, repeatable `--eds`, structural rejections, and the range cases the
   monitor owns.
2. **Fixture unit** (`tests/hw/can/can_decode_fixture_test.cpp`): the smoke EDS
   parses through `EdsLibrary::load` and carries the TPDO mapping, the SDO
   object, the EMCY code and the NMT/heartbeat objects.
3. **CLI contract** (`tests/tools/can_tool_cli_test.sh`): `--help` lists the two
   options; the pairing errors, every binding failure and the capacity overflow
   exit 1; the other three tools reject both options as unknown.
4. **Render unit** (`tests/tools/canmon_decode_output_test.cpp`): the text and
   JSON shapes without a bus.
5. **Virtual-bus smoke** (`tests/hw/can/can_decode_smoke.sh`): a sender emits
   NMT, EMCY, SDO and TPDO frames for node 5 plus one unbound identifier;
   `canmon --decode --eds can0:5:<fixture>` prints the decoded services and the
   unbound frame raw. The test returns 77 (CTest skip) when the virtual bus does
   not start.

### D7. Documentation

The shared usage string documents both options, the pairing rule and the
filter-before-decode rule. `CHANGELOG.md`, the monitor-tool recipe, the
glossaries and this ADR record the mode.

## Non-Goals

- EDS auto-discovery or a directory scan.
- A replay/file input mode; `present()` is ready for it.
- Decoding in `canrx`, `cantx` or `canvbus`.
- Changing the decoder, the registry or the EDS parser.
- Colour output on a terminal (the decoder exposes `colour()`, but the CLI stays
  plain text).
- A `--decode-only` switch that suppresses unbound raw frames; the default keeps
  a monitor honest.

## Consequences

- A user turns a raw monitor into a protocol monitor with one option, and the
  decode layer gains a production consumer in a headless binary.
- A wrong binding stops monitoring instead of printing misleading traffic; the
  message names the binding.
- Filtered NMT traffic leaves node state stale by design, and the recipe says
  so.
- The shared parser now has one capability flag; a future tool that wants
  decoding must ask for it explicitly and add its own tests.
- The module gains one public header (`eds_binding.hpp`), so the
  `public_headers` ceiling in `quality/build-budget.tsv` rises from 569 to 570
  and the header ratio ceiling tightens from 1.6074 to 1.60113.

