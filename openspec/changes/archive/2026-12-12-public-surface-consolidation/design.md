# Design

## Context

See `proposal.md` for the measured classification. Constraints:

- `check_detail_privacy.py` now passes with an empty baseline because the promoted headers
  are public. Demoting a header therefore requires the public includers to stop including
  it — this is the same work `install-public-surface` skipped by promoting.
- The installed-surface test (`tests/packaging/public_headers`) compiles one TU per
  installed header; a demoted header simply leaves that set, so the test only gets easier.
- The gates already have the pieces: `check_build_budget.py` reads
  `quality/build-budget.tsv`, and the layering gate parses includes and the shim marker.
- `metrics/meter.hpp` (3.02 s, closure 66) is the largest remaining public API and the
  natural pilot: its `detail/layout.hpp` (promoted to `metrics/layout.hpp`) is a member
  layout type, which is the "member by value" rule.
- 57 headers need a decision; 3 are cross-module (`core/*`) and stay; 2 belong to the
  custom-policy change.

## Goals / Non-Goals

**Goals:**

- Public = supported: a header is installed only when a public signature needs its type.
- `header_ratio` < 1.70 and at least 10 headers demoted (the original 25 target is revised
  down after the hot-path/template exceptions).
- A mechanical budget so the surface cannot creep back.

**Non-Goals:**

- Changing type names, namespaces or behavior.
- Reworking the instrument API beyond making members opaque where the rule requires it
  (a redesigned non-template instrument API is a separate, larger change).
- Touching the custom-policy escape hatch (separate change).
- Removing `detail/` or shims.

## Decisions

### D1. Classification is rule-driven, not taste-driven

For each of the 57 headers, apply ADR 0020's rules in order:

1. type in a public signature by value → **keep public**;
2. type only inside a non-template inline body → **demote**, move the definition to
   `src/<module>/`;
3. type as a member by value and not conceptually public → **demote**, make the member
   opaque (`std::unique_ptr<detail::T>` with out-of-line destructor);
4. type in a default argument or `constexpr` → **keep public**;
5. header-only template base/member → **keep public** (documented);
6. hot-path recording state, or a template body that cannot move without explicit
   instantiation of every policy combination → **keep public**, listed in
   `cmake/public-surface.tsv` with a reason and a deadline.

The pilot is `metrics`: `layout.hpp` (member), `seq_lock_bank.hpp`, `registry_slot.hpp`,
`thread_slot.hpp`, `sharded_scalar.hpp`, `welford.hpp`, `probes.hpp`,
`instrument_helpers.hpp` are all implementation machinery behind `meter.hpp`/`counter.hpp`;
expect most to demote, with `instrument_facade.hpp` staying only if it appears in a
signature.

### D2. Demotion is not a rename: the includer must change

A header cannot simply move back to `detail/`; the public header that included it must stop
needing it (rule 2 or 3). Each demotion therefore pairs a move with one of: a definition
moved into a compiled unit, an opaque member, or a small public type extracted from the
detail header. Reviewers get one pair per commit, and the packaging test proves the result
compiles from the installed tree.

*Alternative:* keep the headers public and only add a comment. Rejected — that is exactly the
state ADR 0020 left, and it does not restore "public = supported".

### D3. The budget is two numbers, both shrink-only

`quality/build-budget.tsv` gains `public_headers` (count) next to `header_ratio`. Both may
only fall; a change that raises either must edit the file and explain why in the ADR.
`check_build_budget.py` already implements the ratchet-style semantics for `header_ratio`;
the count is the same mechanism. The metric landed with `shim-removal`; the current baseline
is **566 headers / 1.726 ratio**. Target for this change: ratio < 1.70, count ≤ 556
(at least 10 demotions); both remain shrink-only.

### D4. A list for what cannot yet be demoted

Some helpers cannot move: a type genuinely needed in a signature today but not conceptually
public (e.g. a type returned by a public accessor that should later be an opaque handle), a
header-only template base/member, or recording hot-path state whose indirection would break
the recording-path mandate. Those get a row in `cmake/public-surface.tsv`
(`header<TAB>module<TAB>reason<TAB>deadline`; the checker validates the module against the
header path) and are counted in the budget. The list is shrink-only: a row whose header is no
longer public, is now signature-backed, or whose deadline passed fails.

### D5. Documentation drift is reconciled with custom-policy-definitions

`openspec/specs/app/compile-surface/spec.md` still describes the wrapper path from
`split-application`. `custom-policy-definitions` (ADR 0022) deletes that wrapper and moves
`application_impl.hpp` and `application_impl_definitions.hpp` under `app/detail/`; its delta
updates the main spec on archive. No separate path correction remains in this change — task
1.3 only verifies the synced path. `docs/agents/architecture-rules.md` gains the promotion
rule.

## Risks / Trade-offs

- **[Making a member opaque adds an allocation]** → the affected types are instrument
  layout/registry cold-path objects created during setup. Recording state
  (`seq_lock_bank`, `sharded_scalar`, `welford`, `thread_slot`) is **not** made opaque:
  pointer indirection there would violate the recording-path mandate, so those headers stay
  public and are listed in `cmake/public-surface.tsv` with a reason and a deadline. The
  allocation-trap tests stay green.
- **[Demotion breaks a consumer that used the promoted path]** → intended: the promoted path
  shipped for one release only. `CHANGELOG.md` lists each demoted header.
- **[The 57-header classification is slow]** → batched per module; the pilot (`metrics`, 9)
  settles the mechanics, the rest follows the same two patterns.
- **[Budget blocks a legitimate public addition]** → raising a ceiling is a reviewed edit with
  an ADR line, the same escape hatch as coverage floors.
- **[Surface count and ratio disagree]** → both are recorded; a change that lowers one and
  raises the other must explain it in the ADR.

## Migration Plan

1. Budget and spec verification land first (done: ceilings 566 / 1.726, `app/compile-surface`
   path verified), so any later change can only improve.
2. Pilot `metrics` (9 headers): classify, get the classification reviewed, then make the
   moves and measure.
3. `logging` (21 promotions), then `com` (4), `tracing` (6), `chrono` (5), `app` (5 after the
   custom-policy change), `synchro` (2), `hw` (1), `exec` (1), `core` (3, keep).
4. Land the `public-surface.tsv` gate with the achieved set, then lower the ceilings to the
   achieved values; write the ADR; update the changelog.
5. Rollback: each module batch is independent; the budget file is the only shared state and
   its values follow the tree.

## Open Questions

- Whether the instrument API should eventually return opaque handles instead of
  `Counter*`/`Gauge*`/`Histogram*` (that would allow demoting more of `metrics`). Decided
  after the pilot measurements.
- Whether `header_ratio` should count shims (they are headers without a distinct API). If
  `shim-removal` lands first, the ratio drops for free and the target may tighten.
