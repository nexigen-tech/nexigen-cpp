# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree.

## 1. Release status and budget

- [x] 1.1 Verify and record the release status in the ADR: `git tag` output, the changelog's top section, and the count of shims per module (com 53, exec 53, phm 6, sm 5, hub 1 = 118); verify the ADR states which strategy (immediate removal or one-release window) applies.
- [x] 1.2 Add `quality/shim-budget.tsv` with the counts above and the deadlines, and the count check in `cmake/check_layering.py` (budget above row fails, count below row fails as stale, expired row fails); verify the gate passes on the unmodified tree and fails when a shim is added or a row is not lowered after a removal.

## 2. Remove the subdivision shims

- [x] 2.1 Delete the 53 `com/` subdivision shims (`include/nexigen/com/<name>.hpp` that forward to `com/<topic>/<name>.hpp`), confirm no file includes them, lower the `com` budget row to 0; verify all trees build and the com suite and CAN end-to-end tests pass.
- [x] 2.2 Delete the 53 `exec/` shims (47 subdivision forwards plus 6 `contracts` aliases), move the packaging consumer to the `contracts` paths, lower the `exec` row to 0; verify all trees build and the exec suite, the suite/instance tests and the CLI smoke tests pass.
- [x] 2.3 Delete `include/nexigen/hub/detail/http_parse.hpp` (forward to `core/http_parse.hpp`), lower the `hub` row to 0; verify the hub suite, the metrics HTTP surface and the fuzz target pass.

## 3. Remove the contracts shims

- [x] 3.1 Delete the 6 `phm/` and 5 `sm/` shims and `tests/contracts/shim_compat_test.cpp` in one commit; lower both rows to 0; verify `nexigen_contracts_tests` and `nexigen_contracts_payload_golden_tests` still pass and the packaging consumer builds with the `contracts` paths only.
- [x] 3.2 Verify `cmake/check_layering.py`'s shim self-test still exercises the marker rules with a synthetic fixture after the tree has no shims (so the mechanism stays tested); verify the self-test passes.

## 4. Surface, records, close

- [x] 4.1 Lower the `public_headers` ceiling in `quality/build-budget.tsv` to the measured 568 (685 → 568 installed; the 118th removed file was private) and leave `header_ratio` at 1.732 because it already excluded shims; verify the gate passes and the values are monotone with `public-surface-consolidation`.
- [x] 4.2 Write the ADR (next free number) with the release-status check, the budget mechanism, the removal order and the advisories for a future post-release move; verify the ADR names the gate so the traceability check accepts it.
- [x] 4.3 Update `CHANGELOG.md` with the removed paths grouped by module and the new paths, `docs/agents/architecture-rules.md` (shim = recorded, dated compatibility measure), `docs/architecture.md` (header counts), `GLOSSARY.md` / `GLOSSARY_RUS.md`, and run `cmake/check_vocabulary.py`; verify it passes.
- [x] 4.4 Run `openspec validate shim-removal --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green, the coverage floors hold, and the installed tree still compiles header by header.

## Workflow follow-up

- Archive the change after review (`openspec archive shim-removal`); archiving syncs `quality/shim-retirement` into `openspec/specs/`.
- If a release happens before implementation, switch to the D1 "released" strategy and record the window in the release notes.
