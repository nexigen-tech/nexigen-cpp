# ADR 0088: Logging producer header split — move the anti-spam controller into `spam_shard_state.hpp`

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `split-logging-producer-header`
- **Decision:** Move `detail::SpamProtection`, its free `to_string` overload,
  `detail::message_hash` and their explanatory comments verbatim from
  `include/nexigen/logging/producer.hpp` into the existing installed public
  header `include/nexigen/logging/spam_shard_state.hpp` (after
  `SpamShardState`, same `nexigen::logging::detail` namespace). Keep
  `producer.hpp` as the consumer include point and its `spam_shard_state.hpp`
  and `spam_protection_config.hpp` includes; add `<string>`, `<cstring>` and
  `spam_protection_config.hpp` to the destination and remove only the unused
  `<string>` include from `producer.hpp`. No public API, ABI, namespace, layout,
  behavior, CMake target/file-set, budget, gate or spec change.
- **Gates:** `openspec validate split-logging-producer-header --strict`,
  `openspec validate --specs --strict` (198/0),
  `python3 cmake/check_public_surface.py --root . --report` (549 public, 6
  listed, `spam_shard_state.hpp` backed), `check_header_closure.py` (42
  budgeted headers), `check_json_free.py` (241), `check_layering.py`,
  `check_link_graph.py`, `check_detail_privacy.py`,
  `check_module_namespace.py`, `check_build_budget.py`, `check_ratchet.py`,
  `check_traceability.py`, `gen_scenario_map.py --root . --check` (1 472 /
  4 381 = 33.60 %, 67 gates), `scripts/run-quality-gates.sh`, targeted logging
  tests in COM and COM-free builds, both canonical coverage tiers sequentially
  with `-j 64`, the sequential eight-cell `scripts/run-test-matrix.sh -j 64`,
  and archive-fact checks.

## Context

### Baseline

Baseline on clean `HEAD 20a226af` (after `scenario-traceability-soundness`,
ADR 0087): 19 modules, 603 headers (549 public + 54 detail), 249 `src/` `.cpp`,
20 CLI tools, 198 capabilities, 1 533 requirements, 4 381 scenarios, 86 ADRs
and 370 archived changes. `include/nexigen/logging/producer.hpp` was **1 198
lines** and `include/nexigen/logging/spam_shard_state.hpp` was **49 lines**;
`public-surface.tsv` had 6 rows, `header_ratio` was 1.376, JSON-free headers
were 241, closure > 50 was 2, definitions-support headers were 10 and namespace
exceptions were 11.

`public-surface-wave2` merged `logging/spam_protection.hpp` into
`logging/producer.hpp`, crossing rule 7.2's ~1 000-line review threshold with
no recorded reason. The hot-path producer pipeline is shared by the
asynchronous loggers, so the extra anti-spam implementation made the critical
path harder to review and navigate.

## Decision

### D1. Host header: `include/nexigen/logging/spam_shard_state.hpp`

The anti-spam comment, `class SpamProtection`, free `to_string(const
SpamProtection&)` and `message_hash(...)` moved verbatim to
`spam_shard_state.hpp` after `SpamShardState`. `SpamShardState` stays first so
the controller sees the complete state type. The destination is already an
installed public logging header in `nexigen::logging::detail`, included only
by `producer.hpp`, and owns the per-shard anti-spam state the controller uses.

Required includes in `spam_shard_state.hpp` are `<string>` and `<cstring>` for
`to_string`/`std::strlen`, plus `spam_protection_config.hpp` for
`SpamProtectionConfig` (which brings `core::LogLevel` and `<format>`), alongside
the existing `<atomic>`/`<cstdint>`. `producer.hpp` keeps its
`spam_shard_state.hpp` and `spam_protection_config.hpp` includes and drops only
`<string>`, which became unused after the move. The comment pointing at
`SpamProtection` now names `spam_shard_state.hpp`.

### D2. Preserve behavior and source mapping

The moved definitions are verbatim in logic and documentation. `Producer`
keeps `cached_thread_id()` and all pipeline code; `spam_.check_rate_limit`,
`spam_.check_repeat`, `spam_.set_config`, `message_hash(...)` and
`compose_repeat_summary_record` resolve unchanged through the existing include
of `spam_shard_state.hpp`. No public namespace or signature changes, no
`SpamProtection` layout change (still four atomic fields), and no new
allocation or branch. Existing logging tests include `producer.hpp` via
`logging_test_support.hpp`, so no test logic or annotation moved.

### Rejected alternatives

- **New `logging/spam_protection.hpp` public header** — raises
  `public_headers` 549 → 550 and the header ratio; rejected by the shrink-only
  budget.
- **Private `logging/detail/spam_protection.hpp`** — a public header including
  same-module `detail/` violates rule 3.6 and the zero-ceiling
  `detail-api-baseline.tsv`.
- **`logger_core.hpp` as host** — creates a `logger_core.hpp` ↔ `producer.hpp`
  include cycle.
- **`spam_protection_config.hpp` as host** — widens a widely included
  configuration header and mixes configuration vocabulary with the hot-path
  controller.
- **Reason-only waiver for >1 000 lines** — does not address the reviewability
  problem when a cohesive existing host is available.

## Measurements and verification

After the move:

- `include/nexigen/logging/producer.hpp`: **935 lines** (1 198 → 935);
  `include/nexigen/logging/spam_shard_state.hpp`: **315 lines** (49 → 315).
  Both are below the ~1 000-line threshold.
- `check_public_surface.py --root . --report`: **549** public headers, **6**
  listed rows, `spam_shard_state.hpp` backed (`SpamShardState`, `alignas`);
  `producer.hpp` still backed and no row or ceiling changed.
- `check_header_closure.py`: **42** budgeted headers, closure > 50 stays **2**.
  `check_json_free.py`: **241** JSON-free headers, none reach `nlohmann`.
  `check_build_budget.py`: public headers 549, header ratio **1.376** (549/399),
  JSON reach 1.8 % (10/549), direct carriers 8, closure > 50 2.
  Definitions-support **10**, namespace exceptions **11**.
- `check_layering.py`, `check_link_graph.py`, `check_detail_privacy.py`,
  `check_module_namespace.py`, `check_ratchet.py` (67 gates),
  `check_traceability.py` (198 capabilities) and `gen_scenario_map.py --check`
  (1 472 / 4 381 = 33.60 %, 67 gates) all pass;
  `scripts/run-quality-gates.sh` green.
- Targeted logging tests pass in COM-free (`nexigen_logging_tests`) and COM
  (`nexigen_logging_tests`, `nexigen_logging_com_tests`,
  `nexigen_logging_com_daemon_tests`) builds.
- Canonical coverage tiers sequentially with `-j 64`: `coverage` TOTAL
  **27 089 / 28 004 = 96.7 %** (branches 15 335 / 17 685 = 86.7 %, 51 tests);
  `coverage-com` TOTAL **47 503 / 49 713 = 95.6 %** (branches 25 531 / 30 269 =
  84.3 %, 157 tests). Both green.
- Sequential eight-cell `scripts/run-test-matrix.sh -j 64`: all eight cells
  PASS, zero failures, only existing named skips (`can_vcan_smoke` in all
  cells, `nexigen_install_surface_test` in COM-free cells), 145/252 tests in
  COM-free/COM cells.

## Consequences

No production behavior, diagnostics, wire format, latency path, allocation
behavior, public API/ABI, CMake target or file-set, threshold, floor, coverage
exclusion or scenario-map change. Archive closeout moves ADRs 86 → **87** and
archived changes 370 → **371**; headers 603 (549 public + 54 detail), modules
19, `source_cpp` 249, CLI tools 20, capabilities 198, requirements 1 533 and
scenarios 4 381 stay unchanged. Generated facts regions, the Russian overview
`.doc`, and same-commit `amendment.md` entries for changed ADR/archive facts
are refreshed/verified in closeout.
