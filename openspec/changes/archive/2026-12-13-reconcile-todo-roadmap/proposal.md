# Proposal

## Why

`TODO.md` is the project's roadmap, but nothing checks it, and it still lists work that has
shipped. In the layering section, four bullets are marked open while their changes are
archived:

| Bullet | Evidence it shipped |
|---|---|
| `split-core-runtime` | `openspec/changes/archive/2026-12-12-split-core-runtime`, ADR 0024, `include/nexigen/runtime/` |
| `per-module-cmake` | 17 files `src/*/CMakeLists.txt` with explicit `target_link_libraries`; `check_link_graph.py` covers 28 targets in 18 modules |
| `application-slimming` | explicit `template class Application<...>` instantiations in `src/app/application_{console,file,iceoryx2,null}.cpp` |
| shim removal | `shim-removal` archived, 0 shims, `quality/shim-budget.tsv` at 0 |

A reader of `TODO.md` cannot tell the remaining work from the delivered work, which is the same
drift `close-hygiene` fixed for `openspec/changes/`. `decompose-exec` stays open and is the only
real item in that section: `telemetry_core.hpp` is still 1 047 lines and `application.hpp` 584.

## What Changes

- **Collapse the four delivered bullets into one `[x]` record** in the layering section: one line
  naming the four changes, the archive dates and the gate that keeps them from coming back. The
  deliverables stay readable; the section stops advertising work that is done.
- **Keep `decompose-exec` as the only open item** of that section, with its current scope
  (exec sub-areas, `application.hpp` / `telemetry_core.hpp`).
- **Keep the rest of `TODO.md` untouched**: the `nexigen-hub` dashboard, the JSON "Optional"
  parser bullet, and P3-30/P3-38/P3-40/P3-42 are real open items.

Non-goals: closing `decompose-exec`, the latency gate (P3-40), the quarantine re-admission
(P3-42) or the JSON parser programme; editing any other section of `TODO.md`.

## Capabilities

None. `TODO.md` carries no spec-level behaviour; `.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Files:** `TODO.md` only, plus a `CHANGELOG.md` entry.
- **Gates:** none read `TODO.md`; this change makes the file truthful, not enforced. Making the
  roadmap machine-checked is out of scope.
- **Code / behaviour / APIs:** none.
