# Proposal

## Why

The tree carries **118 forwarding shim headers** — 16 % of its 721 public headers:

| Source | Shims |
|---|---:|
| `com/` subdivision (ADR 0019) | 53 |
| `exec/` subdivision (ADR 0019) | 53 |
| `contracts` move (ADR 0015) | 11 (`phm` 6, `sm` 5) |
| `hub/detail/http_parse.hpp` move | 1 |

Every one is a file that must be installed, parsed, budgeted and excluded from the
repository-use rule; the layering gate already needs a dedicated exemption for them, and
`cmake/tiered`/file lists enumerate them by hand. They were introduced as a compatibility
measure for consumers of a released package.

**There is no release.** `git tag` is empty and `CHANGELOG.md` has a single
`## Unreleased` section, so no shim has ever shipped. Keeping them is pure cost, and they
inflate the surface the previous change (`public-surface-consolidation`) is trying to shrink.

## What Changes

- Verify the release status from the repository itself (`git tag`, then `CHANGELOG.md`) and
  record it in the ADR. If no release exists — the state today — remove **all** shims in this
  change. If a release appears before implementation, fall back to the dated one-release
  window described in `design.md` (budget file with a deadline).
- Remove the 118 shims module by module (subdivision shims first, then the `contracts` ones),
  deleting each file and leaving only the new path.
- Delete `tests/contracts/shim_compat_test.cpp` with the `contracts` shims (its 18
  `std::is_same` assertions exist only to guard the aliases).
- Add `quality/shim-budget.tsv` (`module<TAB>count<TAB>deadline`) and a shrink-only count
  check in `cmake/check_layering.py`: the budget starts at today's counts and must reach zero.
  Adding a shim in a future move requires a budget row, so a compatibility shim is a
  deliberate, recorded act rather than a side effect.
- Tighten the surface budget from `public-surface-consolidation`: header count drops by 118 and
  `header_ratio` falls, so the ceilings are lowered in the same change.
- Update `CHANGELOG.md` (removed paths, with a note that no release shipped them),
  `docs/agents/architecture-rules.md` (a shim is a recorded, dated compatibility measure, not
  a default) and the architecture diagram's header counts.

Non-goals: changing the subdivision layout (ADR 0019 is unchanged), changing the shim
mechanism in the layering gate (it stays available for future moves), and touching any type or
namespace.

## Capabilities

### New Capabilities

- `quality/shim-retirement`: a shim is a recorded compatibility measure with a budget and a
  deadline; the count only decreases; a future shim requires a row; and no shim survives
  without a release that justifies it.

### Modified Capabilities

None. `quality/module-layering` keeps its shim exemption rule; this change only governs how
many shims may exist and for how long.

## Impact

- **Performance / latency / memory:** none at run time. Removing a forwarding header removes
  one include indirection at compile time.
- **Compile time:** small positive effect (one fewer file parsed on the old paths); the real
  gain is repository size and the install surface.
- **Observability:** none.
- **APIs / package:** the old include paths stop existing. With no release, no consumer can be
  affected; the changelog records the paths. If a release existed, this would be a breaking
  change inside the declared window and would need the release-note treatment.
- **Code:** 118 header deletions, `tests/contracts/shim_compat_test.cpp` removal,
  `cmake/check_layering.py` (budget count), `quality/shim-budget.tsv`,
  `quality/build-budget.tsv` (lowered ceilings), `tests/CMakeLists.txt`.
- **Docs:** ADR (next free number), `CHANGELOG.md`, `docs/agents/architecture-rules.md`,
  `docs/architecture.md` header counts, GLOSSARY.
