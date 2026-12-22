# ADR 0086: Public-surface wave 2 — retire six helper rows and lower the public header ceiling to 549

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `public-surface-wave2`
- **Decision:** Retire six `cmake/public-surface.tsv` rows by real header
  moves/merges with no shim, no API expansion and no production behavior change:
  move `exec/control/start_report.hpp` to private `exec/control/detail/`, and
  merge `logging/fixed_text.hpp` into `logging/logger_core.hpp`,
  `logging/spam_protection.hpp` into `logging/producer.hpp`,
  `metrics/thread_slot.hpp` into `metrics/sharded_scalar.hpp`,
  `tracing/id_generator.hpp` into `tracing/span_context.hpp`, and
  `chrono/time_base_seqlock.hpp` into `chrono/time_base_block.hpp`. Update
  module CMake file sets, regenerate both configure-baseline fixtures through
  `NEXIGEN_CONFIGURE_BASELINE`, shrink `cmake/public-surface.tsv` from 12 to
  **6** rows, lower the public-header ceiling 555 → **549** and the
  header-ratio ceiling 1.391 → **1.376** (549/399 = 1.37594 rounded up at three
  decimals), keep JSON-free at 241, and sync specs, docs and facts. The
  remaining six public-surface rows, ten definitions-support rows, eleven
  namespace exceptions and two closure > 50 headers stay explicitly accepted.
- **Gates:** `openspec validate public-surface-wave2 --strict`,
  `openspec validate --specs --strict` (198/0),
  `python3 cmake/check_public_surface.py --root .` (549 public, 6 listed) and
  `--self-test`, `python3 cmake/check_json_free.py --root .` (241),
  `python3 cmake/check_build_budget.py --root .`,
  `python3 cmake/check_header_closure.py --root .`,
  `python3 cmake/check_layering.py --root .`,
  `python3 cmake/check_link_graph.py --root .`,
  `python3 cmake/check_detail_privacy.py --root .`,
  `python3 cmake/check_definitions_support.py --root .`,
  `python3 cmake/check_module_namespace.py --root .`,
  `python3 cmake/check_header_prints.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 tests/quality/spec_consistency_test.py`,
  `python3 tests/quality/install_surface_test.py`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --root . --check` (unchanged 1 465 /
  33.49 %, 67 gates), `scripts/run-quality-gates.sh`, affected
  logging/metrics/tracing/chrono/exec tests in COM and COM-free builds,
  canonical coverage tiers sequentially with `-j 64`, and the full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

Baseline on clean `HEAD bf17f1d3` (after `scenario-traceability-wave6`): 19
modules, 608 headers (555 public + 53 detail), 249 `src/` `.cpp`, 20 CLI
tools, 198 capabilities, 1 532 requirements, 4 374 scenarios, 84 ADRs and 368
archived changes. `cmake/public-surface.tsv` held 12 rows;
`cmake/definitions-support.tsv` held 10 rows (3 `both`, 7 `com_only`);
`cmake/module-namespace-exceptions.tsv` held 11 rows; two public headers
exceeded a closure of 50 (`app/application_events.hpp` 70,
`logging/iceoryx2_logger.hpp` 63); `header_ratio` was 1.391; JSON-free was 241;
JSON reach was 1.8 % (10/555); direct JSON carriers were 8; the scenario map
held 1 465 / 4 374 = 33.49 % bindings and `quality/ratchet.tsv` held 67 gates.

Six rows were removable helper headers whose content could live in an already
accepted public/detail header of the same module, or whose header is genuinely
private:

| Retired row | Destination | Consumers updated |
|---|---|---|
| `exec/control/start_report.hpp` | private `exec/control/detail/start_report.hpp` | `exec/detail/sys_helpers.hpp`, two exec tests, `nexigen_exec_manifest` private file set |
| `logging/fixed_text.hpp` | `logging/logger_core.hpp` (`nexigen::logging::detail`) | `file_logger.hpp`, `iceoryx2_logger.hpp`, `console_sink.hpp`, fixed-text test |
| `logging/spam_protection.hpp` | `logging/producer.hpp` (`nexigen::logging::detail`) | producer include/comment; tests already reach it through producer support |
| `metrics/thread_slot.hpp` | `metrics/sharded_scalar.hpp` (`nexigen::metrics::detail`) | metric instrument headers, `src/metrics/provider.cpp`, metric tests/support |
| `tracing/id_generator.hpp` | `tracing/span_context.hpp` (`nexigen::tracing::detail`) | `tracer.hpp`, `tracer_provider.hpp` |
| `chrono/time_base_seqlock.hpp` | `chrono/time_base_block.hpp` (`nexigen::chrono::detail`) | `time_base_client.hpp`, `time_base_access.hpp`, `time_base_publisher.hpp`, `src/chrono/time_base_clock.cpp`, `tests/chrono/time_base_test.cpp` |

The six remaining rows are structural accepted floors:
`com/error_mapping.hpp`, `com/event_sequence_tracker.hpp`,
`com/event_time_source.hpp`, `core/int128.hpp`, `core/json_field.hpp` and
`synchro/sync_faults.hpp`.

## Decision

### D1. Header moves/merges

- **Exec:** move `start_report.hpp` under `exec/control/detail/` and move it
  from the public `FILE_SET HEADERS` of `nexigen_exec_manifest` to its private
  file set; update the two test includes and `sys_helpers.hpp`.
- **Logging:** move the four bounded-text helpers and their std includes into
  `logger_core.hpp` before its detail classes; delete `fixed_text.hpp` and
  update `file_logger.hpp`, `iceoryx2_logger.hpp`, `console_sink.hpp` and
  `tests/logging/fixed_text_test.cpp`. Move `SpamProtection`, its free
  `to_string` and `message_hash` plus their includes into `producer.hpp`'s
  detail namespace before `Producer`; delete `spam_protection.hpp`. Verify
  `console_sink.hpp`/`console_logger.hpp` closure stays below 50 (measured 33
  and 44 headers after the merge).
- **Metrics:** move `change_detection_active`, slot constants and
  `thread_slot`/`slot_kind_index` plus std includes into `sharded_scalar.hpp`
  before `ShardedScalar`; replace `thread_slot.hpp` includes in counter, gauge,
  state-gauge, explicit/exponential histogram, descriptive-statistics and
  seq-lock-bank headers, `src/metrics/provider.cpp` and metric tests/support;
  delete `thread_slot.hpp`.
- **Tracing:** move `cached_thread_id`, `splitmix64`, `seed_counter`,
  `seed_input`, `IdGenerator` and `next_id` plus std/POSIX includes into
  `span_context.hpp`'s detail namespace; remove the header from `tracer.hpp`
  and `tracer_provider.hpp`; delete `id_generator.hpp`.
- **Chrono:** move the seqlock helpers (`seqlock_*`,
  `time_base_read_attempts`, `TimeBaseWriter`, `TimeBaseReader`) plus std
  includes into `time_base_block.hpp` after the public block definitions;
  update `time_base_client.hpp`, `time_base_access.hpp`,
  `time_base_publisher.hpp`, `src/chrono/time_base_clock.cpp` and
  `tests/chrono/time_base_test.cpp`; delete `time_base_seqlock.hpp`.
- Remove all six rows from `cmake/public-surface.tsv` (12 → 6), remove the
  headers from public file sets, and regenerate
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` via
  `NEXIGEN_CONFIGURE_BASELINE` (never hand-edited).

### D2. Budgets and spec truth

- `quality/build-budget.tsv`: `public_headers` 555 → **549**, `header_ratio`
  1.391 → **1.376**; keep `json_reach_share` 1.8 % (10/549),
  `json_direct_carriers` 8, `header_closure_over_50` 2 and
  `incremental_p95_ms` 669.3 unchanged. `cmake/json-free-headers.txt` stays at
  241 entries and the header-cost sample stays unchanged.
- Sync the authority-bound scenarios in
  `openspec/specs/quality/public-surface/spec.md` (`at most 555` → `at most
  549`) and `openspec/specs/app/compile-surface/spec.md` (`ceiling (555)` →
  `ceiling (549)`) together with the matching MODIFIED deltas; requirement
  headings and counts stay 1 532 requirements / 4 374 scenarios, and
  `tests/quality/spec_consistency_test.py` passes unchanged.

### D3. Documentation and records

Add this ADR and its entries to `docs/adr/README.md`; update
`docs/agents/quality-gates.md` (6 rows / 549 public headers, build-budget
values, accepted floors, JSON-free 241), `docs/agents/architecture-rules.md`
rule 7.4 and refinement log, active current-state docs
(`docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview.md`,
`docs/project-overview-rus.md` plus regenerated `.doc`), and `CHANGELOG.md`.
Scenario map/ratchet stay unchanged (1 465 / 33.49 %, 67 gates).

### Accepted residual floors

| Floor | Count | Record |
|---|---:|---|
| Public-surface rows | 6 | `cmake/public-surface.tsv` (ADR 0023, ADR 0082, this ADR) |
| Definitions-support | 10 (3 `both`, 7 `com_only`) | `cmake/definitions-support.tsv` (ADR 0051) |
| Module namespace exceptions | 11 | `cmake/module-namespace-exceptions.tsv` (ADR 0075) |
| Public headers with closure > 50 | 2 | `app/application_events.hpp` 70, `logging/iceoryx2_logger.hpp` 63 (ADR 0079) |

## Rejected alternatives

- **Promoting helper namespaces or expanding the public API** for the six
  remaining rows — rejected; the rows stay structural accepted floors, and
  removing them requires API/ABI/template redesign outside this change.
- **Forcing definitions-support, namespace-exception or closure > 50 floors to
  zero** — rejected; each is an explicit accepted architectural residence, not
  accidental debt.
- **Weakening the public-surface or build-budget gates** (exemptions, stale
  ceilings, hand-edited configure fixtures) — rejected; the ceilings shrink in
  the same change and stale ceilings fail.
- **Adding compatibility shims** for the moved/merged headers — rejected;
  in-repo consumers move to the owning header or private detail path.
- **Merging `fixed_text` into `format_param.hpp`** — not needed: the
  `logger_core.hpp` hosting keeps `console_sink.hpp`/`console_logger.hpp`
  closures at 33/44, below 50.

## Verification and archive closeout

Static checks are run sequentially: `openspec validate
public-surface-wave2 --strict`, `openspec validate --specs --strict`,
`openspec validate --archived --strict`, the public-surface, JSON-free,
build-budget, header-closure, layering, link-graph, detail-privacy,
definitions-support, module-namespace, header-prints and architecture-docs
checks; spec-consistency and install-surface tests; docs-links, vocabulary,
traceability and ratchet checks; `gen_scenario_map.py --self-test` and
`--root . --check` (unchanged 1 465 / 33.49 %, 67 gates); and
`scripts/run-quality-gates.sh`.

Because public headers and CMake file sets changed, affected
logging/metrics/tracing/chrono/exec tests ran in COM (37 tests) and COM-free
(26 tests) builds, then the canonical sequential eight-cell
`scripts/run-test-matrix.sh -j 64` (all eight PASS, zero failures, existing
named skips only, cell wall times 60/147/80/181/116/232/92/213 s) and both
coverage tiers with `-j 64` (never parallel): `coverage` TOTAL 27 088 / 28 004
= 96.7 %, branches 15 336 / 17 685 = 86.7 %; `coverage-com` TOTAL 47 505 /
49 713 = 95.6 %, branches 25 532 / 30 269 = 84.4 %, including
`nexigen_configure_equivalence`, `nexigen_install_surface_test` and packaging
smoke in both COM modes.

Archive closeout: `graphify update .`; archive; refresh generated facts regions
twice with `check_architecture_docs.py --root . --write`; verify facts:
19 modules, **603 headers (549 public + 54 detail)**, `source_cpp` 249, CLI
tools 20, capabilities 198, requirements 1 532, scenarios 4 374, ADRs **85**,
archived changes **369**; scenario map unchanged 1 465 / 33.49 %, 67 gates;
regenerate `docs/project-overview-rus.doc`; append same-commit `amendment.md`
entries for changed actual facts across predecessor archives and verify
`--check-change-facts`; confirm `docs/adr/README.md` lists all 85 ADRs and
`openspec list` is empty.
