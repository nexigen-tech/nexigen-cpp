# canopen/decoders Specification

## Purpose

Defines the CANopen decoding layer: where the decoded-frame model and the frame decoders live,
what they may depend on, how a non-GUI tool uses them, and what stays with the viewer.

## Requirements

### Requirement: Decoding belongs to the canopen module

The decoded-frame model, the SDO/PDO/NMT/EMCY decoders, the EDS loading and the node registry
SHALL be part of the canopen module and SHALL be usable without any viewer, GUI library or
tool target. The layer SHALL depend only on the canopen module, the hardware CAN message type
and `core`.

#### Scenario: The decode layer builds without a viewer

- **WHEN** a tree is configured with every viewer disabled
- **THEN** the decode target is built and its tests run, and no viewer target is required

#### Scenario: The decode layer has no GUI dependency

- **WHEN** the declared links and includes of the decode target are inspected
- **THEN** they name no ImGui, GLFW, OpenGL or `tools/` target

#### Scenario: Decoding is available to a CLI

- **WHEN** a CLI tool links the decode target
- **THEN** it can decode SDO, PDO, NMT and EMCY frames without linking a viewer model library

### Requirement: The viewer keeps only presentation and its own history

The viewer SHALL keep its record ring, its reindex pass over that ring, its window and its
presentation state. The viewer SHALL call the decode layer for every decoded value and SHALL
NOT carry its own decoder, registry or EDS loader.

#### Scenario: The viewer carries no decoder

- **WHEN** the files under `tools/nexigen-canview/canopen/` are listed
- **THEN** only the reindex pass and its README remain, and every decoder lives under `include/nexigen/canopen/decode/` or `src/canopen/decode/`

#### Scenario: The reindex pass stays with its history

- **WHEN** the reindex pass is inspected
- **THEN** it still operates on the viewer's record ring and uses the public registry and router types from the decode layer

### Requirement: Decoding behavior is unchanged

The decoded values, their text and JSON forms and the EDS-derived metadata SHALL be identical
to the pre-move behavior for the same input frames and EDS files.

#### Scenario: Fixture frames decode identically

- **WHEN** the recorded fixture frames are decoded before and after the move
- **THEN** every decoded record, node index and payload equals the pre-move output

#### Scenario: Text and JSON rendering is unchanged

- **WHEN** a decoded value is rendered with `to_string`, `std::format` and `to_json`
- **THEN** the output equals the pre-move golden

### Requirement: The decode path is tested headless

The decode tests SHALL be registered in the canopen test suite, run in a tree with no GUI
enabled, and count toward the canopen module's coverage.

#### Scenario: Decode tests run without a viewer

- **WHEN** the test suite of a non-GUI tree runs
- **THEN** the decode tests execute and pass

#### Scenario: Coverage sees the moved lines

- **WHEN** the coverage gate runs
- **THEN** the moved files are scored as part of the canopen module and the existing canopen floor holds
