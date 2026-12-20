# ADR 0040 — CAN wire vocabulary in a rank-1 `wire` module

- **Status:** Accepted
- **Date:** 2026-12-14
- **Scope:** `include/nexigen/wire/can/`, `src/wire/can/`, `include/nexigen/hw/can/`,
  `src/hw/can/`, `src/canopen/`, `tools/nexigen-can*`, `tests/wire/can/`,
  `tests/hw/can/`, `tests/com/com_pubsub_test.cpp`, `tests/tools/`,
  `tests/packaging/consumer/hw_json.cpp`, `cmake/layering.tsv`,
  `cmake/link-targets.tsv`, `cmake/Coverage.cmake`, `cmake/json-free-headers.txt`,
  `cmake/header-cost-sample.txt`, `quality/header-cost.tsv`, `quality/ratchet.tsv`,
  `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview-rus.md`,
  `docs/agents/architecture-rules.md`, `docs/agents/quality-gates.md`,
  `GLOSSARY.md`, `GLOSSARY_RUS.md`, `CHANGELOG.md`, `TODO.md`
- **Change:** `openspec/changes/extract-wire-module`
- **Spec:** `wire/can-vocabulary`
- **Gates:** `cmake/check_layering.py`, `cmake/check_link_graph.py`,
  `cmake/check_module_namespace.py`, `cmake/check_architecture_docs.py`,
  `cmake/check_json_free.py`, `cmake/check_ratchet.py`,
  `cmake/check_header_closure.py`, `cmake/check_vocabulary.py`,
  `scripts/run-quality-gates.sh`, `tests/packaging/smoke_test.sh`

## Context

The CAN frame vocabulary (`CanMessage`, its enums and flags, `CanMessageBatch`,
`CanChannelStatus`, `CanChannelState`, the event codes) lived in `hw`, rank 6,
next to drivers and channel configuration. That placement contradicted rule 2.1
("a type lives in the lowest module that every user can depend on") and made
the rank table lie. `canopen` included `hw` through one header only — the CAN
message header, in 11 files — and nothing else from `hw`; its primary target
linked `nexigen_core nexigen_hw_can`, while `nexigen_hw_can` itself linked only
`core`. Tools need the wire formats, not drivers. The include closure of the
message header is 10 headers: 4 from `core` and 6 from `hw/can`.

## Baseline (2026-12-14)

Measured before the move with `git grep` over `include/`, `src/`, `tools/`,
`tests/`, `examples/`; namespace-qualified symbol uses:

| Symbol | Uses | Files |
|---|---:|---:|
| `CanMessage` | 290 | 94 |
| `CanMessageBatch` | 157 | 28 |
| `CanMessageKind` | 166 | 34 |
| `CanMessageOrigin` | 40 | 12 |
| `CanErrorFlags` | 45 | 9 |
| `CanFrameFlags` | 63 | 28 |
| `CanTimestampSource` | 35 | 17 |
| `CanChannelState` | 54 | 11 |
| `CanChannelStatus` | 97 | 24 |
| `event_rx`/`event_tx`/`event_error`/`event_overload`/`event_bus_idle`/`event_status` | 34 | — |

The ten headers are included by 75 files; the six compiled units
(`can_message.cpp`, `can_message_batch.cpp`, `can_error_flags.cpp`,
`can_frame_flags.cpp`, `can_channel_status.cpp`, `vocabulary_json.cpp`) lived
under `src/hw/can/`; 10 headers total. Verification with `git grep -o`
reproduces the uses within ±10 %: `CanMessage` 292, `CanMessageBatch` 160,
`CanMessageKind` 166, `CanMessageOrigin` 40, `CanErrorFlags` 45,
`CanFrameFlags` 63, `CanTimestampSource` 35, `CanChannelState` 54,
`CanChannelStatus` 97, event codes 34. The header-cost anchor
`hw/can/can_message.hpp` has median 458 ms (recorded as 453.2 ms in
`quality/header-cost.tsv`, p95/max 458.0 ms).

No release tag exists (`git tag` is empty; version `0.1.0`), so the move costs
no external consumer and the ABI job skips when there is no previous tag.

## Decision

### D1. `wire`, rank 1, namespace `nexigen::wire::can`

The new module owns `include/nexigen/wire/can/` and `src/wire/can/`, builds the
STATIC target `nexigen_wire` (alias `nexigen::wire`, exported as
`nexigen::wire`), links `PUBLIC nexigen_core` and depends on no other `nexigen`
module. Its rank is 1, beside `runtime`, because the only lower module is
`core` (rank 0). The module has a `FILE_SET HEADERS` for all ten headers and
uses `nexigen_precompile`.

### D2. Membership criterion: plain wire vocabulary only

A header belongs in `wire` when it describes a value that travels on a wire or
is derived from one and its include closure is `core` plus `wire` only. It
never includes `com`, `chrono`, `app`, `recorder`, `hw`, `logging` or
`metrics`; the rank-1 row makes a violation fail `check_layering.py`. The
module is telemetry-free and owns no runtime boundary (ADR 0005).

- **Moved:** `can_message`, `can_message_batch`, `can_message_kind`,
  `can_message_origin`, `can_error_flags`, `can_frame_flags`,
  `can_timestamp_source`, `can_channel_state`, `can_channel_status`,
  `can_event_code`; the six compiled units follow the headers.
- **Kept in `hw`:** `can_driver`, `can_driver_capabilities`,
  `i_can_message_sink`, `can_channel_config`/`_set`/`_name`/`_tracker`,
  `can_message_ring`, `can_monitor_filter`, `can_service_names`,
  `can_tool_options`, `eds_binding`, and everything under `hw/can/com/`
  (transport glue that needs `com`, `chrono`, `recorder` and `app`).

### D3. Binary layout and historical wire identity are contracts

`CanMessage` keeps `alignas(8)`, field order, offsets and size (112 bytes);
`CanMessageBatch` and `CanChannelStatus` keep their layout. Both
`IOX2_TYPE_NAME` constants keep the historical strings
`"nexigen.hw.can.CanMessageBatch"` and `"nexigen.hw.can.CanChannelStatus"`; a
comment beside each constant says the spelling is a wire identity, not a
reflection of the C++ namespace. Existing `.nxrec` sessions stay readable, and
the schema descriptors in `hw/can/com/` keep building from those constants.
`tests/wire/can/can_wire_golden_test.cpp` pins `sizeof`, `alignof`, every field
offset, `max_payload == 64` and both strings; it was written and proven to fail
on a field addition before the move. `tests/wire/can/can_vocabulary_test.cpp`
pins `to_string`, `from_string`, JSON and `std::formatter` contracts.

### D4. No alias, no shim

`quality/shim-budget.tsv` stays at zero. The move is one atomic edit of
declarations and call sites; no forwarding header or `using` alias keeps the
old spelling alive. There is no release tag, so no external consumer exists to
preserve.

### D5. Ranks and links

`cmake/layering.tsv` adds `wire 1` and lowers `canopen` from 7 to 4; its
remaining dependencies are `core` 0, `wire` 1, `logging` 3, `metrics` 3. `hw`
stays at 6 because its adapters still reach `app`, `recorder` and `com`.
`nexigen_hw_can` links `PUBLIC nexigen_core nexigen_wire`; `nexigen_canopen`
links `PUBLIC nexigen_core nexigen_wire` and drops `nexigen_hw_can`;
`cmake/check_link_graph.py` reports no new direct link needed for
`nexigen_hw_can_com`.

### D6. Rejected alternatives

- **`contracts`:** contracts is rank 3 (above `wire`'s consumers need) and is
  shared lifecycle/state vocabulary; CAN wire values are plain bus data and
  would force `contracts` to own type-specific layout and event codes.
- **`core`:** core is rank 0 vocabulary/serialization/settings; putting
  ten CAN domain headers there would grow the foundational module and blur
  `core`'s role.
- **Staying in `hw`:** leaves `canopen` at rank 7 and makes tools depend on
  hardware adapters for wire formats; it contradicts rule 2.1.
- **The name `communication`:** collides with the `com` transport module's
  name and its vocabulary/transport split; `wire` names exactly the wire-format
  boundary between `com` (transport) and `hw` (drivers/adapters).

### D7. Coverage ratchet adjustment

Moving the six compiled vocabulary units out of `hw` changed the scored line
set, not the tests: all tests pass in both trees. The non-COM measurement for
`wire` is 94.7 % lines / 82.6 % branches and `hw` is 59.2 % / 57.9 % (COM:
`wire` 97.3 % / 84.2 %, `hw` 82.2 % / 70.2 %). `quality/ratchet.tsv` records
`coverage.module wire 94.7` and `coverage.branch wire 82.6` at the measured
non-COM floor (target equal to floor, date `-`), and lowers `coverage.module hw`
to 59.2 and `coverage.module.com hw` to 82.2 under this ADR because the removed
well-covered units now score under `wire`; no other existing ratchet row
changes. `check_ratchet.py` accepts the two decreases because this ADR names
`coverage.module`, `coverage.module.com` and `coverage.branch`.

### D8. Registries, docs and baseline

`cmake/json-free-headers.txt` lists the nine moved JSON-free headers under
`wire/can/`; `cmake/header-cost-sample.txt` samples
`wire/can/can_message.hpp`, re-measured at median 442.6 ms (within 3.4 % of the
458 ms anchor, inside the ±5 % tolerance); `quality/header-cost.tsv` is
regenerated with `cmake/measure_header_cost.py`. The architecture docs, mermaid
diagram, `docs/agents/architecture-rules.md`, both glossaries and `CHANGELOG.md`
describe the new module and boundary. No release tag exists, so the ABI job
skips; no binary compatibility obligation applies.

### D9. Verification

- `python3 cmake/check_layering.py`, `check_link_graph.py`,
  `check_module_namespace.py`, `check_architecture_docs.py` (and its self-test),
  `check_json_free.py`, `check_header_closure.py`, `check_vocabulary.py`,
  `check_ratchet.py` and `scripts/run-quality-gates.sh` pass; the layering and
  link-graph baselines still contain no rows.
- `scripts/validate.sh --tier coverage` is green: `wire` 94.7 % lines
  (250/264) and 82.6 % branches (152/184); `hw` 59.2 % / 57.9 %. The COM tier is
  green: `wire` 97.3 % / 84.2 %, `hw` 82.2 % / 70.2 % (`coverage.module.com`).
- The full CTest suite passes in `build-verify` (110 tests),
  `build-verify-clang` (87), `build-release-com` (212), `build-asan-com` (247)
  and `build-tsan-com` (232); allocation-trap and latency tests are part of
  those runs. `tests/packaging/smoke_test.sh build-release-com` passes, the
  installed `nexigen::wire` target and ten headers are present, the consumer
  compiles `nexigen::wire::can::CanChannelState`, and no installed
  `hw/can/can_message.hpp` exists.
- The full-tree tidy gate is green. Its baseline was refreshed for pre-existing
  path/line drift from earlier module moves and for clang-tidy 21; the moved
  `wire` headers add no new finding.
- `openspec validate extract-wire-module --strict` passes. `git tag` is empty,
  so the ABI job skips its first-release check.

## Consequences

- `canopen` no longer includes or links `hw`, and tools include wire formats
  directly; ranks now reflect the include graph.
- Source-breaking namespace and include-path change is documented in
  `CHANGELOG.md` (unreleased); no shim is kept. The wire layout and identity
  strings are preserved and pinned by tests.
- The `wire` module is a lowest-rank leaf for future bus wire formats; behavior
  and adapters remain in `hw`, and transport remains in `com`.
- Follow-ups (not implemented here): `recorder/schema_layout.hpp` could move to
  a future `wire::schema` (removing `hw -> recorder` and `synchro -> recorder`),
  and `can_client`/`can_tool_options`/`eds_binding` could move to `tools`
  (removing `hw -> app` and lowering `hw`).
