# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, the headless tree with every viewer disabled, and one GUI tree. The
moved tests and the fixture frames are the behavior oracle.

## 1. Baseline

- [x] 1.1 Record the baseline in the ADR draft: the 23 files and 2 300 lines of `canview/canopen`, the split (decoders 1 040, model/registry 895, EDS 208, reindex 155, README 2), the per-file fan-in inside the viewer (`canopen_registry` 8, `eds_library` 6, `router_bindings` 6, `co_decoded` 5, `canopen_decoder` 3), and the canopen coverage figures (95.0 line / 85.0 branch); verify the numbers reproduce.
- [x] 1.2 Capture goldens for the move: run the existing `canopen_decode_test` and record the decoded output, the `to_string`, `std::format` and `to_json` forms for the fixture frames and EDS files; verify the goldens are committed under `tests/canopen/fixtures/` and pass on the unchanged tree.

## 2. Decode target skeleton

- [x] 2.1 Create `src/canopen/decode/CMakeLists.txt` with `nexigen_canopen_decode` (alias `nexigen::canopen::decode`), its file sets, links to `nexigen_canopen` and `nexigen_core`, and PCH; add the target to the export set and to `cmake/link-targets.tsv`; verify the configure succeeds and the link gate passes with an empty header set.
- [x] 2.2 Verify the layering gate accepts `canopen/decode/*` including `hw/can/can_message.hpp` (rank 7 → 6) and `check_module_namespace` accepts `nexigen::canopen::decode`; verify both pass and no rank row changed.

## 3. Move the decoders

- [x] 3.1 Move `canopen_decoder.{hpp,cpp}`, `sdo_decoder`, `pdo_decoder`, `nmt_decoder`, `emcy_decoder` into `include/nexigen/canopen/decode/` and `src/canopen/decode/` (namespace `nexigen::canopen::decode`), delete the viewer copies, and switch the viewer to the new headers; verify the viewer builds and the decode goldens pass.
- [x] 3.2 Move `co_decoded.{hpp,cpp}`, `canopen_registry.{hpp,cpp}`, `router_bindings.{hpp,cpp}`, `co_runtime.{hpp,cpp}`; verify the registry and router tests pass, the JSON/text goldens are unchanged and the viewer's model compiles against the new paths.
- [x] 3.3 Move `eds_library.{hpp,cpp}`; verify EDS loading tests pass, the viewer's EDS path works in the GUI smoke test, and `tools/nexigen-canview/canopen/` contains only `canopen_reindex` and its README.

## 4. Tests and headless proof

- [x] 4.1 Move `canopen_decode_test.cpp` and the decode portions of `canopen_test.cpp` to `tests/canopen/decode_*`, register them in the canopen suite, and delete them from the viewer's test target; verify they build and pass in a tree with every viewer disabled.
- [x] 4.2 Verify the decode tests link only `nexigen_canopen_decode` (no viewer, no ImGui) and that `ctest -R "canopen_decode"` in the headless tree passes.
- [x] 4.3 Re-run the coverage gate and verify the moved units are scored in the canopen module and the 95.0/85.0 floor holds; if a gap appears, add a test rather than lowering the floor.

## 5. Viewer cleanup, records, close

- [x] 5.1 Remove the viewer's `canopen/` include directory from its targets and confirm no bare include (`"canopen_decoder.hpp"`, `"co_decoded.hpp"`) remains; verify the GUI tree builds and the viewer smoke tests pass.
- [x] 5.2 Raise the `public_headers` ceiling in `quality/build-budget.tsv` by the ten new headers, with the reason recorded in the ADR; verify the budget gate passes and the value is justified in one line.
- [x] 5.3 Write `docs/adr/0028-canopen-decoders.md` (the layer, the secondary target, the namespace, what stays in the viewer, the reuse path for CLI tools); verify the ADR names the gates so the traceability check accepts it.
- [x] 5.4 Update `docs/architecture.md` (canopen module layout with the decode target), `docs/agents/architecture-rules.md` (a domain composition layer belongs to its module, not a tool), `CHANGELOG.md`, `GLOSSARY.md` / `GLOSSARY_RUS.md`; run `cmake/check_vocabulary.py` and verify it passes.
- [x] 5.5 Run `openspec validate canopen-decoders --strict`, `scripts/run-quality-gates.sh` and `scripts/validate.sh --tier coverage`; verify all green, the canopen floor holds, and `tests/packaging/smoke_test.sh` passes with the new exported target.

## Workflow follow-up

- Archive the change after review (`openspec archive canopen-decoders`); archiving syncs `canopen/decoders` into `openspec/specs/`.
- Open the `canmon --decode` follow-up separately, now that the layer is reusable.
