# Design

## Context

See `proposal.md` for the file inventory. Constraints that shape the approach:

- `canopen` is a module at rank 7 with one target `nexigen_canopen`; adding a second target in
  the same module does not change the rank table or the link graph.
- The decoders already depend on canopen primitives and on `nexigen/hw/can/can_message.hpp`
  (`canopen` rank 7 → `hw` rank 6 is a legal downward edge, and `nexigen_canopen` already links
  `nexigen_hw_can`).
- `canopen_reindex` depends on the viewer's `CanRecordRing`; it cannot move. The other moved
  files include only `core`, `canopen` and `hw`, except `canopen_decoder`: its `decode`/`present`
  signatures took the viewer's `CanRecordView` and `CoSummaryRing`. Moving it verbatim would
  make the decode target depend on `nexigen_canview_model` (a cycle). D3a replaces those
  parameters with the frame primitives the class actually reads.
- `co_decoded` carries `to_string`, `std::format` and JSON per the serialization mandate; that
  stays inside the moved files and needs no change.
- The viewer includes the moved headers by bare name (`"canopen_decoder.hpp"`) because its
  include directories point at `canopen/` and `model/`; after the move, includes become
  `nexigen/canopen/decode/...` and the bare include directories are removed.
- Coverage is scored per module; the moved units land in `canopen`, where the floor is already
  recorded (95.0 line / 85.0 branch in `quality/ratchet.tsv`).

## Goals / Non-Goals

**Goals:**

- One home for decoding: `nexigen::canopen::decode`.
- Headless tests and a reusable target for `canmon` and future daemons.
- The viewer shrinks to presentation plus its own history.

**Non-Goals:**

- Adding a `--decode` mode to `canmon` (becomes a small follow-up once the layer exists).
- Changing any decoding rule, EDS handling or COB-ID routing semantics.
- Moving the record ring, the reindex pass or any UI code.
- Introducing a new module or changing the rank table.

## Decisions

### D1. A secondary target in the same module

```
include/nexigen/canopen/decode/*.hpp
src/canopen/decode/*.cpp
src/canopen/decode/CMakeLists.txt      # nexigen_canopen_decode, alias nexigen::canopen::decode
```

`nexigen_canopen_decode` links `nexigen_canopen` (which already brings `nexigen_hw_can`) and
`nexigen_core`. It is added to the export set and to the ownership file sets like any other
target. Rank unchanged: `canopen` stays 7.

*Alternative:* a separate module `canopen_decode`. Rejected: it would need a rank row, an
ADR, and it is not a different layer — it is the composition of canopen primitives.

*Alternative:* put the files into `nexigen_canopen` itself. Rejected: the base data-plane
primitives should stay lean, and a tool that only needs `PdoDecode` should not pull the
registry and EDS loader.

### D2. What moves and what stays

Moves (20 files, 2 143 lines): `canopen_decoder`, `co_decoded`, `canopen_registry`,
`router_bindings`, `co_runtime`, `sdo_decoder`, `pdo_decoder`, `nmt_decoder`, `emcy_decoder`,
`eds_library`. Nineteen move byte-for-byte; `canopen_decoder` moves with the API seam in D3a.

Stays in the viewer: `canopen_reindex` (155 lines, over `CanRecordRing`), the record ring, the
UI.

`router_bindings` moves even though it names `CanOpenRegistry`: both move together, and the
result is generic (`collect_bindings`, `rebuild_router`) — a CLI needs exactly that.

### D3a. The decoder takes frame primitives, not a viewer record view

`CanOpenDecoder::decode`/`present` took `CanRecordView` and `CoSummaryRing`. The class now takes
`decode(const CanMessage&, std::uint8_t map_epoch, std::uint64_t now_ns)` and
`present(const CanMessage&, std::uint8_t map_epoch, const CanOpenDecoder::CompletedWrite* write)`.
The viewer resolves its sparse journal by record sequence and maps `CoSummaryEntry` onto the
small nested `CompletedWrite` (index, subindex, size). Decoding behaviour, including the
mapping-epoch and completed-write rules, is unchanged; the decode golden pins it. This is +17
lines in the moved header and the only deviation from the verbatim move.

### D3. Namespace and names

Namespace `nexigen::canopen::decode`. Type names are unchanged (`CanOpenRegistry`, `CoDecoded`,
`SdoDecoder`, …). The `using canopen::CobIdRouter` alias in `router_bindings.hpp` stays valid
inside the new namespace.

*Alternative:* keep `nexigen::canview::canopen`. Rejected: the layer is not viewer-specific and
the namespace is the API.

### D4. Tests move to `tests/canopen`

`canopen_decode_test.cpp` and the decode portions of `canopen_test.cpp` become
`tests/canopen/decode_*` and are registered in the canopen suite, which builds in every tree.
The viewer keeps `views_test`, `heatmap_test`, `implot_smoke` and the capture/model tests.

Goldens: the moved tests already assert decoded output; they are the behavioral oracle. The
task adds a JSON/text golden for `CoDecoded` so the move cannot quietly change rendering.
The viewer-only cases stay behind: the sparse summary journal, `CanOpenStats`,
`SessionEdsBinding`, reindex and the GUI tests do not move.

### D5. The viewer's include switch

The viewer's `canopen/` include directory is removed from its targets; every include becomes
`#include <nexigen/canopen/decode/...>`. The registry is constructed by the viewer but owned by
the model library, unchanged.

### D6. Gate coverage

`check_layering.py` sees the new headers under `canopen` (rank 7) including `hw` (rank 6) —
legal. `check_link_graph.py` needs the new target in `cmake/link-targets.tsv` and its links in
`src/canopen/decode/CMakeLists.txt`. `check_module_namespace.py` requires the headers to
declare `nexigen::canopen...` — the new namespace is a sub-namespace, so it passes. The
`quality/build-budget.tsv` `public_headers` ceiling grows by 10; that row is raised once with a
reason in the ADR.

### D7. Reuse proof without scope creep

The moved, headless tests are the proof that decoding works without a viewer. A `canmon`
`--decode` mode is deliberately not part of this change: it is new user-visible behavior and
deserves its own spec delta, which is now cheap.

## Risks / Trade-offs

- **[The viewer's include directories change and a hidden bare include breaks]** → the build
  fails immediately; the viewer commit compiles on its own.
- **[Public header count rises by 10]** → expected and recorded; the alternative (detail-style
  hidden headers) would make the layer unusable by other tools.
- **[`canopen` coverage floor dips while the new units are under-tested]** → the tests move in
  the same change and the floor is re-measured; if a gap appears, a test is added rather than
  the floor lowered.
- **[Two targets in one module confuse linkage]** → documented in `src/canopen/CMakeLists.txt`
  and the ADR; the decode target is the only one tools need.
- **[A future decoder lands back in the viewer]** → the duplication gate does not cover this;
  the architecture rule states that decode belongs to the module, and review enforces it.

## Migration Plan

1. Add the target, namespace and file sets with the moved files, but keep the viewer on the
   old copies while the library compiles.
2. Move the decoders group, then the model/registry group, then EDS loading; each commit
   compiles and the old copies are deleted per group.
3. Switch the viewer, remove its include directories, run the viewer GUI smoke tests.
4. Move the tests to `tests/canopen`, run them headless, re-measure coverage.
5. Write the ADR, update docs, raise the header ceiling once.
6. Rollback: each group is an independent commit; the viewer copy returns with it.

## Open Questions

- Whether `canmon` should get a `--decode` mode next, or whether the first CLI consumer is a new
  `canopen-decode` tool. Decided after the layer exists.
- Whether `CoDecoded` should move into `contracts` (it is a value type). Leaning no: it is the
  canopen module's domain model, not shared vocabulary.
