# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
every tree that builds the CAN tools (COM enabled): `build-release-com`, `build-asan-com`,
`build-tsan-com`, the headless tree with every viewer disabled, and one GUI tree. The COM-off
`build-verify` and `build-verify-clang` trees do not build the CAN tools, so the CAN CLI
contract and the virtual-bus smoke are not registered there. The CAN CLI contract and the
virtual-bus smoke are the behavior oracle.

## 1. Baseline and fixture

- [x] 1.1 Record the baseline in the ADR draft: `canmon` is 192 lines and prints raw frames only; the decode layer exposes `CanOpenDecoder::decode(message, epoch, now)`, the registry capacity is 128 and `EdsLibrary::load` returns the dictionary; verify the figures against the tree.
- [x] 1.2 Add a fixture EDS for node 5 under `tests/hw/can/fixtures/` covering at least one PDO mapping, one SDO object, one EMCY code and the NMT/heartbeat objects; verify it parses through `EdsLibrary::load` in a small check and is reused by the smoke test.

## 2. Options and validation

- [x] 2.1 Extend `CanToolOptions` with `decode` and `eds` (channel, node, path) and `parse_tool_options` with a capability parameter; `canmon` passes decode enabled, the other tools reject the options with the usage error; verify the parser unit tests and `can_tool_cli_test.sh` exit codes.
- [x] 2.2 Validate at startup: malformed value, unknown channel, node outside 1..127, unreadable file, EDS parse failure, duplicate `(channel, node)`, capacity overflow — each exits 1, names the binding and opens no bus. `--decode` without `--eds` and `--eds` without `--decode` exit 1 with usage; verify each case in `can_tool_cli_test.sh`.
- [x] 2.3 Update the usage string with both options and the note that filters apply before decoding; verify `--help` exits 0 and lists them.

## 3. Decode path and output

- [x] 3.1 In `canmon`, load each EDS through `EdsLibrary`, bind into a `CanOpenRegistry`, construct the decoder and call `rebuild()` before the bus opens; verify a valid binding starts and an invalid one fails fast with no output.
- [x] 3.2 In the loop, decode each filtered frame with `decoder.decode(message, 0, now_ns)`; print a bound frame as one decoded line (text) or as `CoDecoded` JSON plus `channel`, and an unbound frame exactly as today; verify with the fixture frames that a bound PDO/SDO/NMT/EMCY prints decoded and an unbound id prints raw.
- [x] 3.3 Extract the rendering into `tools/nexigen-canmon/decode_output.{hpp,cpp}` (pure `render(CoDecoded, channel, json)`) and add a unit test covering the text and JSON shapes; verify the tool and the test both use it.

## 4. Tests

- [x] 4.1 Extend `tests/tools/can_tool_cli_test.sh` with the contract cases from `design.md` D6, including the other tools rejecting the two options; verify the script passes in all trees.
- [x] 4.2 Add a virtual-bus decode smoke (extend `tests/hw/can/can_virtual_e2e.sh` or add `can_decode_smoke.sh`): a sender emits SDO, PDO, NMT and EMCY frames for the fixture node, `canmon --decode --eds ...` runs for a bounded time, and the output contains the four decoded services; mark it skipped when `/dev/vcan` or the virtual backend is unavailable, and verify it passes under the existing vcan harness.
- [x] 4.3 Verify the monitor needs no GUI: build the headless tree with every viewer disabled and confirm `canmon` links `nexigen_canopen_decode` and no viewer target (`ldd`/link line inspection).

## 5. Record and close

- [x] 5.1 Write `docs/adr/0029-canmon-decode.md` (the consumer, the option syntax shared with the viewer, fail-fast validation, the filter-before-decode rule, the output shapes, the non-goals); verify the ADR names the gates so the traceability check accepts it.
- [x] 5.2 Update `CHANGELOG.md`, the CAN tool usage documentation, `docs/agents/monitor-tool-recipe.md` (a monitor that decodes uses the shared layer), `GLOSSARY.md` / `GLOSSARY_RUS.md`; run `cmake/check_vocabulary.py` and verify it passes.
- [x] 5.3 Run `openspec validate canmon-decode --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green, the `tools` coverage floor holds and the new lines are covered.

## Workflow follow-up

- Archive the change after review (`openspec archive canmon-decode`); archiving syncs `canopen/decode-cli` into `openspec/specs/`.
- Consider a replay/`--eds-file` follow-up once a user asks for many-node monitoring.
