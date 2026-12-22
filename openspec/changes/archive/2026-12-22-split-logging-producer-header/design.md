# Design

## Context

See `proposal.md` — Why. On clean `HEAD 20a226af`, `logging/producer.hpp` is
1 198 lines and `logging/spam_shard_state.hpp` is 49 lines. `public-surface-wave2`
moved `SpamProtection`, `to_string(SpamProtection)` and `message_hash` into
`producer.hpp` when retiring `spam_protection.hpp`; that crossed rule 7.2's
~1 000-line review threshold without a recorded reason.

The tree constrains the host choice:

- `public_headers` is at its shrink-only ceiling **549**; creating a new public
  header would require raising the ceiling, which this change rejects.
- A public header may not include its own `detail/` (`check_detail_privacy.py`,
  `cmake/detail-api-baseline.tsv` ceiling 0); moving the code to
  `logging/detail/` and including it from `producer.hpp` is therefore not an
  option.
- `logger_core.hpp` already includes `producer.hpp`, so hosting the code there
  and including it back from `producer.hpp` would create a header cycle.
- `spam_protection_config.hpp` is a JSON-free configuration header included by
  several logger/settings headers; adding hot-path controller code there would
  widen its include closure for every config consumer and mix configuration
  vocabulary with the engine.
- `spam_shard_state.hpp` is already a public installed header in
  `nexigen::logging::detail`, is currently included only by `producer.hpp`,
  and owns the per-shard anti-spam state used by `SpamProtection`.

## Goals / Non-Goals

**Goals:**

- Move the anti-spam controller and message hash from `producer.hpp` into
  `spam_shard_state.hpp`, bringing `producer.hpp` below ~1 000 lines
  (measured target about 937) without changing behavior, API, ABI, performance,
  public header count, include closure budgets, JSON reachability, registries
  or build targets.
- Preserve every `@scenario` annotation source path/line mapping, existing
  test names and assertions, and the installed header list.
- Record the decision and measurements in ADR 0088 and the refinement log.

**Non-Goals:**

- No split of the other large headers (`tracing/tracer_provider.hpp` 1 157
  lines, `metrics/exponential_histogram.hpp` 1 146 lines) in this change; each
  remains a separate follow-up if desired.
- No new header, public-surface row, definitions-support row, namespace
  exception, CMake target, test removal/relaxation or gate change.
- No behavior, diagnostics, wire-format, latency or allocation change; no
  rename of `SpamProtection`, `SpamShardState`, `message_hash` or their
  namespace.

## Decisions

### D1. Host header: `include/nexigen/logging/spam_shard_state.hpp`

Move the block from `producer.hpp` lines 101–361 — the anti-spam comment,
`class SpamProtection`, `inline std::string to_string(const SpamProtection&)`,
`inline std::uint64_t message_hash(...)` — into `spam_shard_state.hpp` after
`SpamShardState`, in the same `nexigen::logging::detail` namespace. This keeps
the anti-spam state and its controller together, keeps the header installed
and public without adding a new path, and avoids the detail-privacy and
public-header-ceiling constraints.

Required includes in `spam_shard_state.hpp`: `<string>` and `<cstring>` (for
`to_string`/`std::strlen`), `<nexigen/logging/spam_protection_config.hpp>`
(for `SpamProtectionConfig`; it already brings `core::LogLevel` and
`<format>`), with the existing `<atomic>`/`<cstdint>`. `producer.hpp` keeps
`#include <nexigen/logging/spam_shard_state.hpp>` and
`#include <nexigen/logging/spam_protection_config.hpp>` (the latter is still
used by `Producer`'s `SpamProtectionConfig` member and setter) and prunes only
includes that are genuinely unused after the move. `SpamShardState` stays
before `SpamProtection` so the controller sees the complete state type.

Alternatives rejected:

- **New `logging/spam_protection.hpp` public header** — raises
  `public_headers` 549 → 550 and the header ratio; rejected by the shrink-only
  budget.
- **Private `logging/detail/spam_protection.hpp`** — a public header including
  same-module `detail/` violates rule 3.6 and the zero-ceiling
  `detail-api-baseline.tsv`.
- **`logger_core.hpp` as host** — creates a `logger_core.hpp` ↔
  `producer.hpp` include cycle.
- **`spam_protection_config.hpp` as host** — widens a widely included
  configuration header and mixes vocabulary with the hot-path controller.
- **Only recording a reason for >1 000 lines** — does not address the
  reviewability problem when a cohesive existing host is available.

### D2. Preserve behavior and source mapping

The moved definitions are verbatim in logic and documentation. `Producer`
keeps `cached_thread_id()` and all pipeline code; `spam_.check_rate_limit`,
`spam_.check_repeat`, `spam_.set_config`, `message_hash(...)` and
`compose_repeat_summary_record` resolve unchanged through the existing include
of `spam_shard_state.hpp`. No public namespace or signature changes, no
`SpamProtection` layout change (still four atomic fields), and no new
allocation or branch. Existing tests (`tests/logging/spam_protection_test.cpp`,
`suppression_test.cpp`, `rotation_test.cpp`, `producer_test.cpp`,
`logger_counters_test.cpp`) include `logging_test_support.hpp` →
`producer.hpp`, so they continue to compile and verify the same assertions
without moving annotations.

### D3. Measurements and gates

After the move verify:

- `wc -l include/nexigen/logging/producer.hpp` < 1 000 (expected ~937) and
  `spam_shard_state.hpp` expected ~310;
- `check_public_surface.py --root . --report` still reports 549 public headers,
  6 listed rows, and `spam_shard_state.hpp` signature-backed (`SpamShardState`,
  `SpamProtection` must remain declared/referenced in `producer.hpp`);
- `check_header_closure.py` still reports 42 budgeted headers and
  `header_closure_over_50` stays 2; `spam_shard_state.hpp` and `producer.hpp`
  closure stay within budget and below 50;
- `check_json_free.py` stays 241 and `spam_protection_config.hpp` remains
  parser-free; `check_layering.py`, `check_link_graph.py`,
  `check_detail_privacy.py`, `check_module_namespace.py`,
  `check_build_budget.py`, `check_ratchet.py`, `check_traceability.py` and
  `gen_scenario_map.py --check` stay green;
- targeted logging CTests in COM and COM-free builds pass; because headers
  change, run canonical coverage tiers and the sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` (never parallel) with no test-name or
  count change.

### D4. Records and archive

Add `docs/adr/0088-logging-producer-header-split.md` (Accepted, 2026-12-22)
with baseline/after line counts, host rationale, rejected alternatives and
verification; add its row to `docs/adr/README.md`; append a dated refinement
log entry to `docs/agents/architecture-rules.md`; add an Unreleased
`CHANGELOG.md` entry; update active docs only where they state the changed
header-size fact. No spec delta (`skip_specs: true`); expected facts keep
requirements 1 533 / scenarios 4 381 unchanged and move ADRs 86 → 87 and
archived changes 370 → 371. Archive closeout refreshes generated facts twice,
regenerates `docs/project-overview-rus.doc`, appends same-commit
`amendment.md` entries to predecessor archives with `expected-facts.tsv` for
`adrs: 87` and `archived_changes: 371`, and verifies `--check-change-facts`.
If ADR 0088 is added before archive, rebase `expected-facts.tsv` `before`
`adrs` 86 → 87 (after stays 87).

## Risks / Trade-offs

- **Public-surface backing gate** — `spam_shard_state.hpp` is a detail-namespace
  public header; after adding `SpamProtection`/`message_hash` the gate must
  still find them backed by a declaration in another public header. Keep the
  existing `Producer` member and setter usage/declaration visible; do not add a
  `public-surface.tsv` row or raise the ceiling. If the heuristic fails,
  retain a declaration reference in `producer.hpp` and re-run
  `check_public_surface.py --report`.
- **Closure growth** — moving includes to `spam_shard_state.hpp` could change
  closure budgets or JSON-free reachability; verify both gates before and
  after. The header is included only by `producer.hpp`, which already includes
  `spam_protection_config.hpp`, so the producer closure should be unchanged
  and the destination remains below 50.
- **Source/annotation drift** — no annotation moves; keep `producer.hpp` line
  numbers of remaining code unchanged relative to the new file layout only by
  deletion of the moved block; run `gen_scenario_map.py --check` to confirm the
  map stays 1 472 / 4 381 = 33.60 % with 67 gates.
- **Archive facts** — adding ADR 0088 and archiving the change moves `adrs` and
  `archived_changes`; append amendments to all predecessor archives in the same
  commit and verify `--check-change-facts`.

## Migration / Rollout

No consumer migration: `producer.hpp` remains the include path and includes
`spam_shard_state.hpp`; no symbols are renamed or removed. Rollback is a revert
of the header move and documentation commit. No production binary, CMake
target or test expectation changes.
