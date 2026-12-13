# Design

## Context

See `proposal.md`. Facts that shape the approach:

- `cmake/check_layering.py` already recognizes the shim marker, validates that a shim contains
  only a forward plus aliases, and allows a shim to include upward. It has no notion of count.
- Shims are installed through their owning target's public file set (ADR 0019), so they are
  part of the package surface and the installed-header budget.
- The release status is checkable in-repository: `git tag` is empty and `CHANGELOG.md` has one
  `## Unreleased` section. No shim has shipped.
- `tests/contracts/shim_compat_test.cpp` (73 lines, 18 `is_same` assertions) is the only
  in-repository consumer of the `contracts` shims; the packaging consumer does not use them.

## Goals / Non-Goals

**Goals:**

- Zero shims when the repository has never released the old paths.
- A budget that forces the same cleanup if a future move happens after a release.
- No loss of the mechanism: a future post-release move still gets a shim, but with a row.

**Non-Goals:**

- Reverting the subdivision (ADR 0019 stays).
- Changing the layering gate's shim exemption semantics.
- Touching consumers outside the repository.

## Decisions

### D1. Release status decides the strategy

```sh
git tag            # empty today
head -1 CHANGELOG.md
```

- **No release (today):** every shim is removed in this change. No deprecation window, no
  aliases, no compatibility test. The changelog records the removed paths and the replacement.
- **A release exists:** the shims for paths that release exposed get a budget row with a
  deadline of one release, are removed in the next change after that release, and the
  changelog/release note lists them. Paths never released are removed immediately.

The decision and the evidence are recorded in the ADR.

### D2. Budget rows are per module and shrink-only

`quality/shim-budget.tsv`:

```
# module	count	deadline	reason
com	53	2027-03-31	subdivision shims (ADR 0019); removed in shim-removal
exec	53	2027-03-31	subdivision shims (ADR 0019); removed in shim-removal
phm	6	2027-03-31	contracts move (ADR 0015); removed in shim-removal
sm	5	2027-03-31	contracts move (ADR 0015); removed in shim-removal
hub	1	2027-03-31	http_parse move; removed in shim-removal
```

The count is computed by `check_layering.py` from the marker, compared to the row, and the file
ends at all-zero rows (the header stays so a future shim has an obvious home). Adding a shim
requires raising a row — a reviewed, recorded act.

*Alternative:* delete the budget file after cleanup. Rejected: the next post-release move would
rediscover the rules; an all-zero table is a cheap instruction.

### D3. Removal order and the compat test

1. `com` (53): subdivision shims; no aliases, only a forward. Delete the files,
   confirm no include remains (the gate already checks), build all trees.
2. `exec` (53): 47 subdivision shims plus 6 `contracts` aliases
   (`app_state`, `application_state`, `root_state_query`, `state_ack`, `state_command`,
   `state_result`). Delete the files, move the packaging consumer to the `contracts` paths,
   confirm no include remains, build all trees.
3. `hub` (1): `hub/detail/http_parse.hpp` forwards to `core/http_parse.hpp`. Delete.
4. `phm` (6) and `sm` (5): `contracts` move; these carry `using` aliases. Delete the files and
   the remaining `tests/contracts/shim_compat_test.cpp` in one commit; the `contracts` golden
   test keeps covering the types themselves.

The `check_layering` self-test keeps a synthetic shim fixture so the marker rules stay tested
after the tree has none.

### D4. Surface budgets follow

`public-surface-consolidation` records the installed header count and `header_ratio`. Removing
the shims lowers the installed count by 117 (the 118th file, `hub/detail/http_parse.hpp`, was
private and never installed), so the `public_headers` ceiling is lowered to the measured 568.
`header_ratio` already excluded shims and stays at 1.732; lowering it without a measurement
change would fail the gate. The series still only shrinks the surface.

### D5. Documentation of what disappears

`CHANGELOG.md` lists the removed paths by module with the new path for each duplicate-free
group (the subdivision shims are many but mechanical: `exec/<name>.hpp` →
`exec/<topic>/<name>.hpp`). The ADR records the release-status check as the reason.

## Risks / Trade-offs

- **[A downstream consumer outside the repository uses an old path]** → only possible if a
  release shipped it; the release-status check is the guard. With no tag, there is nothing to
  break.
- **[A shim is load-bearing without being marked]** → the gate already rejects unmarked
  forwarding headers only if they include upward; the removal task greps each removed path
  across the tree to confirm nothing includes it.
- **[The shim budget becomes a home for new debt]** → rows require a release reference in the
  reason; the ADR states that a shim without a released consumer is a defect.
- **[Removing 118 files obscures history in review]** → split by module (5 commits), each
  verified by the gate and a full build; the graph rebuild is expected churn.

## Migration Plan

1. Verify release status; record it.
2. Add the budget with today's counts; wire the count check; green with the tree unchanged.
3. Remove `com`, then `exec`, then `hub`, then `phm`/`sm` + the compat test; lower the budget
   after each.
4. Lower the surface ceilings; write the ADR; update the changelog and docs.
5. Rollback: each module commit is independent; the budget rows return with the shims.

## Open Questions

- Whether the shim marker should require a `// nexigen-shim: expires <release>` field in the
  marker itself. That would duplicate the budget row; deferred until a post-release move
  actually needs it.
