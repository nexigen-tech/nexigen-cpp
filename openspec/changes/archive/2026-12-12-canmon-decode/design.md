# Design

## Context

See `proposal.md`. Facts that shape the approach:

- The CAN tools share one option parser (`can::parse_tool_options`) and one usage string
  (`can::can_tool_usage`); `CanToolOptions` currently has no decode fields. `canview` parses
  its own `--eds <ch>:<node>:<path>` in `tools/nexigen-canview/cli.cpp` — the monitor should
  use the same spelling so the two tools teach one syntax.
- `CanOpenDecoder` offers `decode(message, map_epoch, now_ns)` (feed + render, live path) and
  `present(message, map_epoch, write)` (stateless, for replays). The live monitor needs
  `decode` with epoch 0, because it has no configuration history.
- `CanOpenRegistry::bind(channel, node, alias, colour, dictionary, eds_path, replace)` returns
  `InvalidArgument`/`Conflict`/`ResourceExhausted`; capacity is 128. `EdsLibrary::load(path)`
  returns the dictionary or a diagnostic.
- The monitor's loop already filters frames and formats text/JSON; the decode step slots
  between the filter and the formatter.
- The CLI contract test (`tests/tools/can_tool_cli_test.sh`) drives every CAN tool's exit codes
  and the virtual-bus end-to-end script already runs a sender, cantx, canvbus, canrx and
  canmon against `vcan`.

## Goals / Non-Goals

**Goals:**

- `canmon --decode --eds ...` prints protocol records for bound nodes and never loses a frame.
- Startup validation is fail-fast and names the offending binding.
- One option syntax across `canview` and `canmon`.
- A headless, testable consumer for the decode layer.

**Non-Goals:**

- EDS auto-discovery or a directory scan.
- A replay/file input mode (a separate change; `present()` is ready for it).
- Decoding in `canrx`/`cantx`/`canvbus`.
- Changing the decoder, the registry or the EDS parser.
- Colour output on a terminal (the decoder exposes `colour()`, but the CLI stays plain text).

## Decisions

### D1. Options live in the shared parser behind a capability flag

`CanToolOptions` gains `bool decode` and `std::vector<EdsBinding> eds`. `parse_tool_options`
gains an optional capability parameter (default: no decode) so `canrx`, `cantx` and `canvbus`
keep rejecting `--decode`/`--eds` with the existing usage error, while `canmon` passes
`decode = true`. `EdsBinding` is a small struct (`channel`, `node`, `path`) with
`to_string()`.

*Alternative:* pre-scan `argv` in `canmon` and strip its flags. Rejected: it duplicates the
parsing loop and makes the error messages inconsistent between tools.

*Alternative:* a separate `canmon` parser. Rejected for the same reason; one parser is the
project's pattern.

### D2. Startup sequence

```
parse options -> validate decode prerequisites -> build channel list
  -> load each EDS (EdsLibrary::load) -> bind (registry.bind) -> registry complete
  -> construct CanOpenDecoder(registry) -> rebuild()
  -> open the bus -> loop
```

Every failure before `open` returns exit code 1 with a message naming the binding
(`--eds can0:5:path: <reason>`). No frame is printed on a failed start.

### D3. Live decode uses `decode()`

For each filtered frame: `decoder.decode(message, 0, now_ns)`. This advances NMT/heartbeat/SDO
state exactly as the viewer's live path does. `present()` is deliberately not used; it is the
replay entry and would leave the protocol state behind.

### D4. Output shape

- text, bound: `[<channel>] <CoDecoded::to_string()> signals: <name>=<value>, ...`
- text, unbound: unchanged `[<channel>] <CanMessage::to_string()>`
- JSON, bound: `CoDecoded::to_json` object plus `"channel": "<name>"`
- JSON, unbound: unchanged `CanMessage` JSON

The `channel` field is added at the tool level, not in the library, because the library does
not know the tool's channel names.

### D5. Filters first

The existing `MonitorFilter` runs before the decode step. A filtered frame is never fed to the
decoder, so NMT state is not advanced by traffic the user excluded — the same rule the viewer
follows for its filtered views.

*Trade-off:* a user who filters out NMT frames will see node states that lag reality. That is
the honest consequence of "what you filter is what you see", and it is documented in the
usage text.

### D6. Tests

1. **CLI contract** (`tests/tools/can_tool_cli_test.sh`): `--help` lists the two options;
   `--decode` without `--eds` → 1; `--eds` without `--decode` → 1; malformed value → 1;
   missing file → 1; a second identical binding → 1; and the other three tools reject the
   options.
2. **Decode smoke** (extend the virtual-bus script or add `can_decode_smoke.sh`): run a sender
   that emits one SDO, one PDO, one NMT and one EMCY frame for a fixture node with a fixture
   EDS, run `canmon --decode --eds ...` for a bounded duration, and compare the lines with a
   golden that contains the decoded services.
3. **Formatter unit** if the printing is extracted into a helper (recommended:
   `tools/nexigen-canmon/decode_output.{hpp,cpp}` with a pure `render(CoDecoded, channel,
   json)` function) so the shape is tested without a bus.

### D7. Documentation

The usage string documents the two options and the filter interaction; an ADR records the
consumer and the decision; `CHANGELOG.md` notes the new mode. The monitor-tool recipe gains a
line: a monitor that can decode uses the shared layer, never its own decoder.

## Risks / Trade-offs

- **[Option creep in the shared parser]** → the capability flag keeps decode options out of the
  other tools, and the CLI contract test asserts they are rejected.
- **[Filtered NMT frames give a stale state]** → documented; the alternative (always feeding
  the decoder, printing selectively) would make the monitor's output depend on hidden input.
- **[An EDS parse failure at startup stops monitoring]** → intended: a monitor with a wrong
  binding is worse than a monitor that refuses to start, and the message names the binding.
- **[The live decoder allocates or blocks]** → the decoder is the same code the viewer runs at
  60 Hz over the same ring; the monitor's display path is cold and already formats strings.
- **[Golden output is brittle]** → the smoke asserts the service and node columns, not the
  full line, so wording changes do not break it.

## Migration Plan

1. Extend the parser and options with the capability flag; add the CLI contract cases (red).
2. Add the EDS loading and registry construction with fail-fast; make the contract cases pass.
3. Wire the decode step and the two output shapes; add the formatter helper and its unit test.
4. Add the virtual-bus decode smoke with the fixture EDS.
5. Docs, ADR, changelog; full validation.
6. Rollback: the option is additive and off by default; reverting the tool commit restores the
   raw monitor with no library change.

## Open Questions

- Whether a future `--decode-only` (suppress unbound raw frames) is worth a flag. Not now: the
  default keeps a monitor honest.
- Whether the EDS binding list should be readable from a file (`--eds-file`) for many nodes.
  Deferred; the repeatable option covers the common case.
