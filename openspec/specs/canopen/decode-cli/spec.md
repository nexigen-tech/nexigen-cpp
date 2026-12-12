# canopen/decode-cli Specification

## Purpose

Defines the monitor's CANopen decode mode: how a user asks for decoding, how EDS bindings are
declared and validated, what is printed for bound and unbound frames in text and JSON, and
that the mode works without any GUI.

## Requirements

### Requirement: Decoding is opt-in and needs at least one EDS binding

The monitor SHALL decode frames only when `--decode` is given. `--decode` SHALL require at
least one `--eds <channel>:<node>:<path>` binding, and `--eds` SHALL require `--decode`.
Either combination missing its counterpart SHALL fail with the usage error and exit code 1
before the bus is opened.

#### Scenario: Decode without bindings is rejected

- **WHEN** `canmon --decode` runs without an `--eds` option
- **THEN** it prints the usage error, exits 1 and opens no bus

#### Scenario: A binding without decode is rejected

- **WHEN** `canmon --eds can0:5:node5.eds` runs without `--decode`
- **THEN** it prints the usage error, exits 1 and opens no bus

#### Scenario: A valid binding enables decoding

- **WHEN** `canmon --decode --eds can0:5:node5.eds` runs against a bus where node 5 is active
- **THEN** frames of node 5 are printed as decoded records

### Requirement: EDS bindings are validated before monitoring starts

Each `--eds` value SHALL use the `<channel>:<node>:<path>` form with the channel name the tool
knows and a node id in 1..127. The path SHALL be readable and SHALL parse as an EDS file.
A malformed value, an unknown channel, an out-of-range node, an unreadable file, a parse
failure, a duplicate `(channel, node)` pair, or more bindings than the registry capacity SHALL
fail with exit code 1 and a message naming the offending binding, before any frame is printed.

#### Scenario: A malformed binding fails

- **WHEN** `--eds can0:node5.eds` is given
- **THEN** the monitor reports the malformed value and exits 1

#### Scenario: An unreadable or invalid EDS fails

- **WHEN** `--eds can0:5:/nonexistent.eds` is given, or the file is not a valid EDS
- **THEN** the monitor reports the path and the parse failure and exits 1, and no frame is printed

#### Scenario: A duplicate pair fails

- **WHEN** the same `<channel>:<node>` is bound twice
- **THEN** the monitor reports the duplicate and exits 1

#### Scenario: Capacity overflow fails

- **WHEN** more than the registry capacity (128) of bindings are given
- **THEN** the monitor reports the limit and exits 1

### Requirement: Bound frames become decoded records, unbound frames stay raw

A frame whose `(channel, node)` is bound SHALL be printed as one decoded record. A frame whose
node is not bound SHALL be printed exactly as the monitor prints it today. In text mode a
decoded record SHALL be the decoder's one-line rendering prefixed with the channel, followed by
the decoded signal names and values; in JSON mode it SHALL be the decoder's JSON object with the
channel added.

#### Scenario: A bound PDO prints a decoded line

- **WHEN** a PDO frame of a bound node is received
- **THEN** the monitor prints one line containing the channel, the node, the service and the decoded signals, not the raw frame

#### Scenario: An unbound frame is unchanged

- **WHEN** a frame of a node with no binding is received
- **THEN** the monitor prints the same raw text or JSON line it prints without `--decode`

#### Scenario: JSON adds the channel

- **WHEN** `--json --decode` is used and a bound frame is decoded
- **THEN** the emitted JSON object contains the decoded fields and a `channel` field

### Requirement: Filters apply before decoding

The existing channel, identifier, kind and origin filters, and the errors-only mode, SHALL be
applied to a frame before it is decoded or printed.

#### Scenario: A filtered-out frame is neither decoded nor printed

- **WHEN** a filter excludes a frame
- **THEN** the monitor prints nothing for it, in decode mode as in raw mode

### Requirement: Decode mode needs no GUI

The monitor with `--decode` SHALL link the canopen decode layer and SHALL NOT require or link
any viewer, ImGui, GLFW or OpenGL target, and SHALL build in a tree with every viewer disabled.

#### Scenario: Decode mode builds headless

- **WHEN** the tree is configured with every viewer disabled
- **THEN** `canmon` builds with `--decode` support and the monitor's tests pass
