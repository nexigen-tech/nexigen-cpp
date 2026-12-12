# ADR 0021 — A compatibility shim is a recorded, dated measure

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/`, `quality/shim-budget.tsv`,
  `cmake/check_layering.py`, `tests/contracts/`, `docs/agents/`
- **Change:** `openspec/changes/shim-removal`

## Context

The tree carries 118 marked forwarding headers:

| Source | Shims |
|---|---:|
| `com/` subdivision (ADR 0019) | 53 |
| `exec/` subdivision (ADR 0019) | 53 |
| `contracts` move (ADR 0015) | 11 (`phm` 6, `sm` 5) |
| `hub/detail/http_parse.hpp` move | 1 |

Every one is installed through its owning target's public file set, so it is part of the
package surface and of the installed-header budget. A shim was introduced as a compatibility
measure for consumers of a released package.

### Release status at the time of the decision

The repository itself answers whether a released consumer can depend on an old path:

- `git tag --list` prints nothing (0 tags; `git describe --tags --always` falls back to the
  commit `b415f97`).
- `CHANGELOG.md` has a single release section, `## Unreleased — install-public-surface`;
  there is no dated or tagged release section.

No shim has ever shipped, so no consumer outside the repository can include an old path.

## Decision

### Strategy: immediate removal

Because there is no release, **all 118 shims are removed in this change**. There is no
deprecation window, no namespace alias and no compatibility test. The changelog records each
removed path and its replacement. The dated one-release window in `design.md` applies only if
a release appears before implementation; then only the paths that release exposed get a budget
row and are retired one release later.

### The shim budget

`quality/shim-budget.tsv` records one row per module
(`module<TAB>count<TAB>deadline<TAB>reason`). The count is computed by
`cmake/check_layering.py` from the `// nexigen-shim: forwards to <header>` marker and compared
to the row:

- a module with more marked shims than its row fails, naming the module and the new shim;
- a row whose count is above the measured count fails as stale, so a removal must lower it in
  the same change;
- a row whose deadline has passed fails, naming the row.

The table starts at today's counts (53/53/6/5/1) and ends at all-zero rows; the header stays
so a future shim has an obvious home. Adding a shim therefore requires a reviewed budget edit
and a reason naming the release that exposed the old path. The gate is
`quality/shim-budget`, implemented by `cmake/check_layering.py`.

### Removal order

1. `com` (53): subdivision shims, a forward and nothing else.
2. `exec` (53): 47 subdivision shims plus 6 `contracts` aliases
   (`app_state`, `application_state`, `root_state_query`, `state_ack`, `state_command`,
   `state_result`). The aliases are deleted with the subdivision shims, and the packaging
   consumer moves to the `contracts` paths in the same step.
3. `hub` (1): `hub/detail/http_parse.hpp` forwards to `core/http_parse.hpp`.
4. `phm` (6) and `sm` (5): `contracts` shims; these carry `using` aliases and are deleted
   together with the last of `tests/contracts/shim_compat_test.cpp`.

Repository code outside a compatibility test never includes a shim; the layering gate already
enforces that. Each module is removed with a full build and the module suite before the next.

### The achieved surface

The change removes all 118 shims. The installed public count falls from 685 to 568: 117 of
the shims were public, while `hub/detail/http_parse.hpp` was under `detail/` and never
installed. The header-to-`.cpp` ratio is unchanged at 1.732 because the ratio already excluded
shims; only the installed-count ceiling moves, to `public_headers` 568. A later surface change
may lower it further, but it cannot rise again.

### A future post-release move

A move after a release keeps a shim only for a path that release exposed. The shim gets a
budget row with a deadline of one release, a reason naming the release, and is removed in the
next change after that release. A shim without a released consumer is a defect, not a default.
The layering gate's shim exemption stays in place so the mechanism is available; the budget is
what makes using it deliberate.

Advisory for that future change:

1. Re-run the release-status check (`git tag`, changelog); a shim is justified only for a
   tagged release that exposed the old path.
2. Add one budget row per module with the new count, the release in the reason, and a deadline
   of one release; keep the `// nexigen-shim: forwards to <header>` marker on the shim.
3. Keep the compatibility test only for aliases that release exposed; the packaging consumer
   must keep using the new paths.
4. After the release that retires the path, delete the shim, its test and lower the row in
   one change; an unlowered row fails the gate as stale.

## Consequences

- The installed surface loses 117 forwarding headers (118 files including the private
  `hub/detail` one); the header budget and the architecture notes follow in the same change.
- The old include paths stop existing. With no release, no consumer can be affected; the
  changelog lists the removed paths and their replacements.
- A shim count can never grow silently: growth and stale rows both fail the quality gates.
- The mechanism remains tested even when the tree has no shims, through the synthetic shim
  fixtures in `tests/quality/layering_gate_test.py`.
