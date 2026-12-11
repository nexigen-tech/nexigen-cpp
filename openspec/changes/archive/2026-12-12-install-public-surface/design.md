# Design

## Context

See `proposal.md` for the counts. Constraints:

- 54 public headers include their own module's `detail/`; the reason differs per case:
  member by value, return type by value, inline body only, or an enum/utility that is
  simply a helper.
- `detail/` headers are not compiled by themselves (no rule forbids it) and are not
  attached to a target today; `module-surface` introduces `FILE_SET HEADERS`, which makes
  "is this header public?" a CMake fact.
- The layering gate already has a dated, shrink-only baseline; this gate reuses its parsing
  and date logic instead of growing a second dialect.
- The packaging smoke test (`tests/packaging/smoke_test.sh`) installs to a scratch prefix
  and builds one consumer; it is the natural home for the self-containment test.

## Goals / Non-Goals

**Goals:**

- `detail/` is private in the package as it already is across modules.
- The installed header set equals the public header set, checked mechanically.
- The 54 cases are migrated with a rule per case and never grow.

**Non-Goals:**

- Changing public type names or semantics.
- Renaming `detail/` to `private/` (a cosmetic change with a large diff).
- Deciding module composition; `layering-contracts` did.
- Making `detail/` uninstallable for adapters that are themselves header-only adapters —
  an adapter header is public and belongs to the adapter file set, its own `detail/`
  helpers stay private.

## Decisions

### D1. Gate first, exclusion last

`cmake/check_detail_privacy.py` lands with the pre-existing pairs recorded in
`cmake/detail-api-baseline.tsv` (deadline 2027-03-31, one reason per row, a committed row
ceiling), so the debt is visible and cannot grow from the first commit. `module-surface` had
already switched the install rule to `FILE_SET HEADERS` and recorded the resulting breakage of
the 54 public headers as an accepted regression, so this change migrates the headers first,
then deletes each module's rows; the exclusion itself needs no per-module switch.

*Alternative:* exclude `detail/` first and fix the breakage the package reports. Rejected:
  it breaks every consumer until the migration finishes, and the repository's own tests
  would not notice (they use the source tree, not the installed tree).

### D2. One rule per case, in this order

For a public header that includes `detail/x.hpp`:

1. **Signature** — the type appears in a public signature by value: promote the header (and
   the type) to the module's public set. It is already API.
2. **Inline body** — the type is used only inside an inline function body: move the
   definition of that function into a compiled unit and keep a declaration.
3. **Member by value** — the type is a member: make the member opaque (`unique_ptr` to a
   `detail` type with out-of-line destructor) or promote the type if it is conceptually
   public.
4. **Utility used in a default argument or `constexpr`** — promote; a default argument is
   part of the signature.
5. **Header-only template** — the `detail` type is a base or a member of a public template
   (`Counter`, `Gauge`, the histograms, `Meter`): promote the header and keep the type name.
   A template body cannot move to a compiled unit without fixing every policy
   instantiation, and an opaque member would allocate, so promotion is the only rule that
   keeps the wait-free recording path and arbitrary `Concurrency`/`Access`/`Reset`
   combinations. The promoted header keeps the `detail` namespace and the type names; the
   `detail/` file is removed and every includer names the promoted path, so the installed
   surface owns the definitions a template consumer needs.

`metrics/meter.hpp` is the pilot: it uses `detail/layout.hpp` for member layout, so case 3
applies (opaque) or the layout type is promoted if it is genuinely part of the meter's
contract.

*Alternative:* promote everything. Rejected: it grows the public surface instead of
shrinking it, which is the opposite of the goal.

### D3. Reuse the ownership map

When `module-surface` has landed, "public header" is the union of public `FILE_SET
HEADERS`; before that, it is the path rule (not under `detail/`). The gate reads the
ownership JSON if present and falls back to the path rule, so the two changes can land in
either order.

### D4. Self-containment test builds one TU per installed header

`tests/packaging/public_headers` generates `#include <nexigen/<header>>` for each installed
public header, compiles them against the installed prefix with the package's include
directories, and runs as part of `smoke_test.sh`. One TU per header (not one TU with all)
catches a missing include that another header would otherwise mask. The list is generated
from the install manifest, so it cannot drift.

*Alternative:* compile a single umbrella TU. Rejected: it hides missing includes.

### D5. Deprecation is informational, not a compatibility copy

Consumers that included a `detail/` header directly lose it when the file stops being
installed. Keeping a compatibility copy would keep the leak, so the window is informational:
the release note lists the detail headers that disappear and why, and the ADR records the
decision. Promoted types keep their names; a `detail/` header is deleted rather than shimmed,
because it was never part of the installed API and every in-repository includer names the
promoted path. A public header moved between public paths still leaves a shim (ADR 0019).

## Risks / Trade-offs

- **[Promotions grow the public API]** → promotions are limited to types that appear in
  signatures (D2 case 1) or default arguments; anything else goes opaque or into a compiled
  unit.
- **[Opaque members change layout]** → internal only; the public API does not expose the
  member, and the affected types are cold-path configuration (meter layout, logger config).
- **[Removing installed detail breaks a downstream consumer]** → documented, listed in the
  release note, and the ADR explains why the alternative (keeping the leak) is worse.
- **[The 54-case migration is large]** → batched per module, each batch green on all trees
  and with the package test; the baseline makes progress visible and prevents regressions.
- **[Tests use `detail/` heavily]** → tests are allowed to include `detail/` of the module
  under test; the rule applies to public headers only.

## Migration Plan

1. Gate and baseline (54 rows), wired into the runner, CI and CTest.
2. `metrics` pilot (9), then `com` (15), `logging` and `tracing` (8 each).
3. `chrono` (4), `hw`/`synchro` (3 each), `app` (2), `core`/`exec` (1 each).
4. Install exclusion per module as its rows clear; final `install` rule from file sets.
5. Self-containment test in the packaging smoke test.
6. Rollback: the gate and baseline are additive; each module batch is independent and can be
   reverted with its baseline rows restored in the same commit.

## Open Questions

- Whether `detail/` headers should be marked with a compiler attribute or a comment that
  tooling can flag. A comment is enough for the gate; an attribute would need a compiler
  feature.
- Whether the deprecated removal needs a release-note automation. Deferred to release
  tooling.
