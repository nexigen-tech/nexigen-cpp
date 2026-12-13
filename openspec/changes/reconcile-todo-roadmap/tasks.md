# Tasks

## 1. Confirm the four bullets are delivered

- [ ] 1.1 For each of `split-core-runtime`, `per-module-cmake`, `application-slimming` and the shim removal, locate the archive entry (`ls openspec/changes/archive | grep <slug>`) or the mechanical proof (17 `src/*/CMakeLists.txt`, explicit `template class Application<...>` instantiations, 0 shims). Verify all four have evidence before editing.
- [ ] 1.2 Record the evidence in the replacement line: change slug, archive date, ADR number and the gate that keeps the property.

## 2. Rewrite the layering section

- [ ] 2.1 Replace the four `[ ]` bullets with one `[x]` line: `split-core-runtime` (2026-12-12, ADR 0024, `include/nexigen/runtime/`), `per-module-cmake` (17 `src/*/CMakeLists.txt`, `check_link_graph.py` at 28 targets), `application-slimming` (explicit policy instantiations in `src/app/`), shim removal (`shim-removal`, 0 shims, `quality/shim-budget.tsv` at 0). Verify the line names the proof for each.
- [ ] 2.2 Keep `decompose-exec` as the only `[ ]` bullet in the section, with its current text (`application.hpp` and `telemetry_core.hpp` split, exec sub-areas). Verify the bullet still names the two headers.
- [ ] 2.3 Leave `promote-core-shared-utilities` as the existing `[x]` entry, and leave the `nexigen-hub` dashboard, the JSON "Optional" bullet and P3-30/P3-38/P3-40/P3-42 untouched. Verify with `git diff TODO.md` that no other section changed.

## 3. Close out

- [ ] 3.1 Add a `CHANGELOG.md` entry: the roadmap now matches the tree, with the four collapsed items and the one remaining layering item.
- [ ] 3.2 Run `grep -n '^- \[ \]' TODO.md` and confirm the layering section has exactly one open bullet.
- [ ] 3.3 Run `scripts/run-quality-gates.sh`. Verify it is green (nothing reads `TODO.md`; the check is that the edit did not disturb the tree).
- [ ] 3.4 Archive the change with `openspec archive reconcile-todo-roadmap` and verify `openspec list` shows only the other in-flight change, if any.
