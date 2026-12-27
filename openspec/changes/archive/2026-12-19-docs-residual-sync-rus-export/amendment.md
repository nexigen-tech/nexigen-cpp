# Post-Archive Amendment: docs-residual-sync-rus-export

Date: 2026-12-19
Status: Append-only correction record for
`openspec/changes/archive/2026-12-19-docs-residual-sync-rus-export`.

## Actual facts at closure

The facts recorded by `python3 cmake/check_architecture_docs.py --root .
--show-facts` at closure of the archived change were:

- capabilities: **198**
- requirements: **1519**
- scenarios: **4325**
- ADRs: **56**
- archived changes: **329** at that time; archiving
  `archive-integrity-reconcile` makes archived changes **330**
- unchanged other facts: modules 19, headers 620 (567 public + 53 detail),
  `source_cpp` 249, `cli_tools` 20

## Post-archive restructure of quality/docs-drift

Before the `docs-residual-sync-rus-export` change, `quality/docs-drift` had
4 requirements / 11 scenarios. Its archived delta contains 3 MODIFIED blocks
with the pre-split requirement titles:

- `Active documentation is checked for link and path drift`
- `Forbidden legacy tokens fail outside a narrow allowlist`
- `The gate integrates with static quality checks and fixtures`

After archive, the two long requirement bodies were split into
behavior-scoped requirements. The final `quality/docs-drift` main spec has
**6 requirements / 14 scenarios**, with these requirement names:

- `Active prose documentation is checked for link and path drift`
- `Normative specifications are checked for link drift`
- `Forbidden legacy tokens fail in active prose and specifications`
- `Legacy token exemptions are narrow allowlist entries`
- `The drift allowlist is explicit and fails closed`
- `The gate integrates with static quality checks and fixtures`

The three pre-split archived delta blocks map to the final requirements as
follows:

- `Active documentation is checked for link and path drift` splits into
  `Active prose documentation is checked for link and path drift` and
  `Normative specifications are checked for link drift`.
- `Forbidden legacy tokens fail outside a narrow allowlist` splits into
  `Forbidden legacy tokens fail in active prose and specifications` and
  `Legacy token exemptions are narrow allowlist entries`.
- `The gate integrates with static quality checks and fixtures` remains
  `The gate integrates with static quality checks and fixtures`.

The pre-existing `The drift allowlist is explicit and fails closed`
requirement remained unchanged and was not part of the archived delta.

The authoritative specification is
`openspec/specs/quality/docs-drift/spec.md`. The archived delta under
`specs/quality/docs-drift/spec.md` is the pre-archive plan and does not
describe the final main-spec shape.

## Supersession of expected 1517

The expected value `1517` recorded in the archived `proposal.md`, `design.md`
and `tasks.md` is superseded by the actual final requirements count **1519**.
This amendment is the correction record; the original as-planned expectations
and archived delta remain historical and are not rewritten. Each stale `1517`
line in the archived prose is annotated with the `1519` value and a pointer
to this file.

## 2026-12-27 app-settings-validation archive fact refresh

Date: 2026-12-27
Status: accepted

Current repository facts after the `app-settings-validation` archive (append-only correction; see amendment.md):

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 237
- requirements: 1876
- scenarios: 5696
- adrs: 118
- archived_changes: 410

## 2026-12-27 encapsulate-loader-policy-configs archive fact refresh

Date: 2026-12-27
Status: accepted

Append-only fact correction after the `encapsulate-loader-policy-configs`
archive (see amendment.md). Current repository facts:

- modules: 19
- headers_total: 630
- headers_public: 577
- headers_detail: 53
- source_cpp: 274
- cli_tools: 23
- capabilities: 239
- requirements: 1886
- scenarios: 5736
- adrs: 120
- archived_changes: 412
