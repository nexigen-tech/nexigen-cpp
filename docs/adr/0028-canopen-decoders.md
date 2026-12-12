# ADR 0028 — CANopen decoders belong to the CANopen module

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/canopen/decode/`, `src/canopen/decode/`,
  `src/canopen/CMakeLists.txt`, `cmake/link-targets.tsv`, `tests/canopen/`,
  `tools/nexigen-canview/canopen/`, `tools/nexigen-canview/CMakeLists.txt`,
  `tools/nexigen-canview/model/`, `tools/nexigen-canview/ui/`,
  `tools/nexigen-canview/tests/`, `quality/build-budget.tsv`,
  `docs/agents/architecture-rules.md`, `docs/architecture.md`,
  `CHANGELOG.md`, `GLOSSARY.md`, `GLOSSARY_RUS.md`
- **Change:** `openspec/changes/canopen-decoders`
- **Spec:** `openspec/specs/canopen/decoders/spec.md`
- **Gates:** `cmake/check_layering.py`, `cmake/check_link_graph.py`,
  `cmake/check_module_namespace.py`, `cmake/check_build_budget.py`,
  `cmake/coverage_report.py` (`coverage.module canopen`, `coverage.branch canopen`)

## Context

`canview` carried the only CANopen decoding stack in the project, inside the GUI
tool. `tools/nexigen-canview/canopen/` held 23 files and 2 300 lines that turn
raw `CanMessage` frames into decoded SDO, PDO, NMT and EMCY values, load EDS
files, keep the node registry and rebuild the COB-ID router. Nothing in it
touched ImGui or viewer state except one reindex pass.

The library `nexigen::canopen` already owns the primitives the decoders compose:
`EdsParser`, `EdsDictionary`, `PdoDecode`, `SdoAssembler`, `EmcyEvent`,
`NmtCommandEvent`, `HeartbeatEvent`, `CobIdRouter`. The composition layer was the
only part of the domain that lived in `tools/`.

Consequences before the move:

- `nexigen-canmon` (the CLI monitor) could not show decoded SDO/PDO/EMCY; it
  printed raw frames.
- The decoding tests lived under `tools/nexigen-canview/tests` and were built
  only when the viewer was enabled, so a headless build did not test the decode
  path at all.
- The canopen module's coverage score could not see about 2 100 lines of its own
  domain logic, because those lines lived in `tools/`.

## Baseline

Measured on 2026-12-12 against commit `32b090f` with `wc -l` over every file
under `tools/nexigen-canview/canopen/`. Fan-in counts the files that include a
header (self-includes excluded), counted with
`grep -rl --include=*.cpp --include=*.hpp "header.hpp" tools/nexigen-canview`.

| Group | Files | Lines | Needs the viewer? |
|---|---|---:|---|
| Frame decoders (`canopen_decoder`, `sdo_decoder`, `pdo_decoder`, `nmt_decoder`, `emcy_decoder`) | 10 | 1 040 | no |
| Decoded model and registry (`co_decoded`, `canopen_registry`, `router_bindings`, `co_runtime`) | 8 | 895 | no |
| EDS loading (`eds_library`) | 2 | 208 | no |
| Reindex pass over the viewer's record ring (`canopen_reindex`) | 2 | 155 | **yes** (`CanRecordRing`) |
| README | 1 | 2 | — |
| **Total** | **23** | **2 300** | — |

Per-file fan-in inside the viewer:

| Header | Fan-in |
|---|---:|
| `canopen_registry.hpp` | 8 |
| `eds_library.hpp` | 6 |
| `router_bindings.hpp` | 6 |
| `co_decoded.hpp` | 5 |
| `canopen_decoder.hpp` | 3 |

The ratchet gated `coverage.module canopen 95.0` line. The 85.0 branch value was
the measured planning baseline; this change turns it into a gate
(`coverage.branch canopen 85.0`) so the moved branch paths stay covered. The
2 143 moved lines were not part of the line score.

One coupling was missed when the change was planned: `canopen_decoder.hpp`
included the viewer's `can_record_view.hpp` and `co_summary_ring.hpp`, so it
could not move verbatim. See D3.

## Decision

### D1. A secondary target in the same module

```
include/nexigen/canopen/decode/*.hpp
src/canopen/decode/*.cpp
src/canopen/decode/CMakeLists.txt      # nexigen_canopen_decode, alias nexigen::canopen::decode
```

`nexigen_canopen_decode` links `nexigen_canopen` (which already brings
`nexigen_hw_can`) and `nexigen_core`. The module rank does not change: `canopen`
stays 7, and the target is a secondary target in `cmake/link-targets.tsv` like
`nexigen_canopen_observability`.

*Alternative:* a separate module `canopen_decode`. Rejected: it would need a rank
row and an ADR, and it is not a different layer — it is the composition of
canopen primitives.

*Alternative:* put the files into `nexigen_canopen` itself. Rejected: the base
data-plane primitives should stay lean, and a tool that only needs `PdoDecode`
should not pull the registry and the EDS loader.

### D2. What moves and what stays

Moves (20 files, 2 143 lines): `canopen_decoder`, `co_decoded`,
`canopen_registry`, `router_bindings`, `co_runtime`, `sdo_decoder`,
`pdo_decoder`, `nmt_decoder`, `emcy_decoder`, `eds_library`.

Stays in the viewer: `canopen_reindex` (155 lines, over `CanRecordRing`), the
record ring, the summary journal, the UI.

`router_bindings` moves even though it names `CanOpenRegistry`: both move
together, and the result (`collect_bindings`, `rebuild_router`) is generic — a
CLI needs exactly that.

### D3. The decoder takes frame primitives, not a viewer record view

`CanOpenDecoder` used the viewer's `CanRecordView` and `CoSummaryRing` in its
`decode`/`present` signatures. Moving it verbatim would make
`nexigen_canopen_decode` depend on `nexigen_canview_model`, which already links
`nexigen_canopen` — a cycle — and would break the spec rule that the layer
depends only on canopen, `hw::can` and `core`.

The class now takes what it actually reads:

- `decode(const nexigen::hw::can::CanMessage&, std::uint8_t map_epoch, std::uint64_t now_ns)`
  for the sequential (ingest/export) path;
- `present(const nexigen::hw::can::CanMessage&, std::uint8_t map_epoch, const CompletedWrite* write)`
  for the recorded path. The viewer looks up its own journal by record sequence
  and passes the completed-write size; the decoder does not see the journal.

`CompletedWrite` is a small nested value (index, subindex, size) on
`CanOpenDecoder`; the viewer maps its `CoSummaryEntry` onto it. Decoding
behaviour, including the mapping-epoch and completed-write rules, is unchanged.

*Alternative:* move `CanRecordView` and `CoSummaryRing` too. Rejected: they are
the viewer's history, and the spec keeps the record ring with its owner.

*Alternative:* keep a viewer-local `CanOpenDecoder` adapter over a frame-level
core. Rejected as unnecessary: only four call sites consume the class, two of
which are the GUI's own decode loops, and the extra indirection buys nothing.

### D4. Namespace and names

Namespace `nexigen::canopen::decode`. Type names are unchanged
(`CanOpenRegistry`, `CoDecoded`, `SdoDecoder`, …). The `using canopen::CobIdRouter`
alias in `router_bindings.hpp` stays valid inside the new namespace.

*Alternative:* keep `nexigen::canview::canopen`. Rejected: the layer is not
viewer-specific, and the namespace is the API.

### D5. Tests move to `tests/canopen` and render goldens

`canopen_decode_test.cpp` and the decode portions of `canopen_test.cpp` become
`tests/canopen/decode_*` and are registered as `nexigen_canopen_decode_tests`,
which builds in every tree. The viewer keeps the record-ring, summary-journal,
stats and GUI tests.

The moved tests are the behavioural oracle; a text/JSON golden in
`tests/canopen/fixtures/decode_golden.txt` pins `to_string`, `std::format` and
`to_json` for the fixture frames and EDS files so the move cannot quietly change
rendering.

### D6. Gate coverage

`check_layering.py` sees the new headers under `canopen` (rank 7) including `hw`
(rank 6) — legal. `check_link_graph.py` needs the new target in
`cmake/link-targets.tsv` and its links in `src/canopen/decode/CMakeLists.txt`.
`check_module_namespace.py` requires the headers to declare
`nexigen::canopen...` — the new namespace is a sub-namespace, so it passes. The
`quality/build-budget.tsv` `public_headers` ceiling grows by 10; that row is
raised once with a reason here.

### D7. Reuse proof without scope creep

The moved, headless tests are the proof that decoding works without a viewer. A
`canmon --decode` mode is deliberately not part of this change: it is new
user-visible behaviour and deserves its own spec delta, which is now cheap.

## Alternatives considered

- **A fourth copy of the decoders for the CLI.** Rejected: two owners drift; the
  viewer's tests would stop being the oracle for the tool.
- **Keeping the decoders as `nexigen::canview::canopen` inside a library.**
  Rejected: the namespace is the API, and the layer is viewer-free.
- **A `--decode` mode for `canmon` in the same change.** Rejected as scope: new
  user-visible behaviour, separate spec delta.

## Consequences

- A decode change compiles one target and the tools that use it instead of the
  viewer's model library.
- The decode path is tested headless and scores in the canopen module's coverage.
- `canview/canopen/` shrinks from 23 files to 3 (reindex header, source and
  README).
- The `public_headers` budget grows by ten. The alternative — hidden detail-style
  headers — would make the layer unusable by another tool.
- `CoDecoded` stays in the canopen module's domain model and does not move into
  `contracts`: it is not shared vocabulary between modules.

## Measured result

Measured on 2026-12-12 after the migration with the same methods as the
baseline; coverage is from `scripts/validate.sh --tier coverage`.

| Metric | Before | After |
|---|---:|---:|
| `tools/nexigen-canview/canopen/` files | 23 | 3 (reindex + README) |
| `tools/nexigen-canview/canopen/` lines | 2 300 | 161 |
| `include/nexigen/canopen/decode/` + `src/canopen/decode/` lines | 0 | 2 160 |
| `public_headers` budget | 559 | 569 |
| `header_ratio` budget | 1.5791 | 1.6074 |
| `coverage.module canopen` line | 95.0 | 96.7 (branch 86.0) |

The moved lines are 2 143; the decode headers gain 17 lines for the `CompletedWrite`
seam and its documentation. The `public_headers` ceiling is raised once because
the ten moved headers are installed API by design (the alternative — hiding them
as `detail/` — would make the layer unusable by another tool). The header/cpp
ratio moves with it: the same translation units are now counted against ten more
public headers.

## Non-goals

- Teaching `canmon` to print decoded values (a follow-up once the layer is
  shared).
- Changing any decoding rule, EDS handling or COB-ID routing semantics.
- Moving the record ring, the reindex pass, the summary journal or any UI code.

## Open questions

- Whether `canmon` should get a `--decode` mode next, or whether the first CLI
  consumer is a new `canopen-decode` tool. Decided after the layer exists.
- Whether `CoDecoded` should move into `contracts` (it is a value type). Leaning
  no: it is the canopen module's domain model, not shared vocabulary.
