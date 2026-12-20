# Design

## Context

Baseline is `HEAD 149f55f` (2026-12-20) with no active changes. The tree is
green; this change is deliberately small and does not open a new architecture
wave. It closes four review-noise items and records the accepted residual
floors so future changes can focus on measured work.

Current measurements:
- 177 `@scenario` annotation lines / 173 unique bindings; 4 duplicate pairs;
  `quality/scenario-map.tsv` has 173 data rows (3.98 %).
- `quality/ratchet.tsv`: 59 gates; 5 rows with `floor == target` still carry
  `2027-03-31`; 3 `traceability.scenario` rows correctly carry the date.
- `cmake/tidy-baseline.tsv`: 164 rows / 480 findings; selected families:
  use-after-move 33/7, suspicious-stringview-data-usage 14/8,
  integer-division 10/4, move-const-arg 9/9,
  suspicious-memory-comparison 4/3 = 31 rows / 70 findings.
- Accepted residual floors (already decided in ADR 0062/0063/0065):
  `header_closure_over_50` 2 (`app/application_events.hpp` 55,
  `logging/iceoryx2_logger.hpp` 64); 8 JSON direct carriers / 10 reachable
  public headers (1.8 %); closures `telemetry_core_impl` 74,
  `application_impl_definitions` 98, `application_impl_state` 36, synchro
  supports 87/76/85, exec supports 17/20; coverage exclusions 7 files / 14
  lines and classified defensive lines `com` 70 / `app` 48.

## Goals / Non-Goals

**Goals:**

- Remove duplicate scenario annotations without changing assertions, test
  names, generator behavior or the 173-binding share.
- Make achieved ratchet rows dateless (`floor == target` → `-`) while keeping
  all floors/targets/ADRs unchanged.
- Put the accepted residual floors in one authoritative quality-gates
  subsection and align overview/brief/architecture prose with the actual
  measured remainder; no new ADR.
- Fix the 31 selected tidy rows / 70 findings in existing code and shrink
  `cmake/tidy-baseline.tsv` to 133 rows / 410 findings, preserving public API,
  documented behavior, allocation/latency contracts and coverage floors.
  **Post-archive amendment:** actual honest residual is 143 rows / 450
  findings; see [amendment.md](amendment.md).

**Non-Goals:**

- No new architecture wave, no compile-surface split, no scenario-wave 2, no
  mutation/tidy full burndown, no product backlog.
- No changes to `cmake/gen_scenario_map.py`, `cmake/check_ratchet.py`,
  `cmake/check_tidy.py`, ratchet floors/targets, coverage exclusions, build
  budgets, headers, `.cpp`, modules, targets or packaging rows.
- No `NOLINT`/suppression, no lowering thresholds, no widening exclusions, no
  new ADR/spec delta.

## Decisions

### D1. One canonical annotation per duplicate pair

Remove exactly these four duplicate annotation lines (keep surrounding code
and assertions byte-for-byte):

| Pair | Keep (canonical) | Remove duplicate |
|---|---|---|
| `synchro/consumer#Epoch change resynchronizes` | `tests/synchro/schedule_tracker_test.cpp` (direct `observation.resync` / `epoch_changed` / skips assertions) | annotation line in `tests/synchro/integration_test.cpp` |
| `synchro/protocol#Past target is realigned` | `tests/synchro/schedule_tracker_test.cpp` (direct `resolve_start` realigned time/flag assertions) | annotation line in `tests/synchro/generator_test.cpp` |
| `synchro/protocol#Past target is rejected` | `tests/synchro/schedule_tracker_test.cpp` (direct rejected `resolve_start`) | annotation line in `tests/synchro/generator_test.cpp` |
| `synchro/protocol#Transport failure preserves the transport cause` | `tests/synchro/protocol_test.cpp` (direct error-model cause assertion) | annotation line in `tests/synchro/generator_test.cpp` |

The generator keeps its deduplicating behavior; tests that still exercise the
scenario retain their assertions and simply lose the redundant metadata line.
Regenerate `quality/scenario-map.tsv`; line numbers for later rows may shift,
but the 173 data rows and 3.98 % share must stay identical.

### D2. Achieved ratchet rows are dateless

`check_ratchet.py` already accepts `-` when `target == floor` and only requires
a date when `target > floor`. Set `target_date` to `-` on exactly the five
rows where `floor == target`:

- `coverage.total -` (95.0/95.0)
- `coverage.total com` (95.0/95.0)
- `mutation.score core` (85.0/85.0)
- `mutation.score chrono` (75.0/75.0)
- `mutation.score com` (65.0/65.0)

Keep `traceability.scenario` rows dated (target 100 > floor). Keep every
floor, target, scope and ADR cell unchanged. Update the `quality-gates.md`
wording from "rows whose target equals a complete 100 % floor may use `-`" to
the general rule "rows whose target equals the floor use `-`".

### D3. Accepted residual floors documented once

Add a dedicated subsection **"Accepted residual floors"** to
`docs/agents/quality-gates.md` (after the ratchet rules) listing the accepted
remainder with existing ADR references:

1. `header_closure_over_50` 2: `app/application_events.hpp` 55 and
   `logging/iceoryx2_logger.hpp` 64 — template/full-class bodies dominate;
   splitting would add support headers without measured payoff (ADR 0065).
2. `json_reach_share` 1.8 % (10/567), 8 intentional JSON direct carriers and
   10 reachable public headers — deliberate keepers (ADR 0059/0065).
3. Measured closure floors: `telemetry_core_impl.hpp` 74 (template-bound
   `TracerProvider`/`MetricProvider`/policy sinks), `application_impl_definitions.hpp`
   98, `application_impl_state.hpp` 36, synchro supports 87/76/85, exec
   supports 17/20 — revisit only with a stable measured win (ADR 0065).
4. Coverage: exclusions 7 files / 14 lines; classified defensive lines `com`
   70 and `app` 48 (ADR 0063) — add tests only when a new deterministic
   fault-injection seam exists; never add exclusions to hide them.
5. Rule: these are accepted floors, not forgotten debt. Do not chase 100 %
   coverage or zero closure for their own sake; do not lower floors or widen
   exclusions. Active dated debt remains separate: tidy baseline (2027-03-31),
   scenario target 100 (2027-03-31), mutation floors below measured scores.

Update stale prose:
- `docs/project-overview-rus.md`: replace "тяжёлые support-заголовки для
  будущей волны" with the accepted residual list; update tidy counts to the
  post-change baseline; regenerate `docs/project-overview-rus.doc` with
  `python3 scripts/regenerate-rus-docs.py`.
- `docs/project-brief.md`: rewrite the compile-surface paragraph so it no
  longer describes wave 3's "следующий тяжёлый слой" as pending; state the
  actual measured floors/keepers and point at the quality-gates subsection.
- `docs/project-overview.md` and `docs/architecture.md`: align compile-surface
  residual wording with the same accepted list where they mention it.
- `docs/agents/quality-gates.md` tidy section: record the shrunk baseline
  (133 rows / 410 findings after this change, from 164/480; **post-archive
  amendment:** actual honest residual is 143 rows / 450 findings, see
  [amendment.md](amendment.md)).

No new ADR: no threshold, budget or decision policy changes; the content is a
consolidation of ADR 0062/0063/0065 decisions.

### D4. Tidy quick slice: five high-signal families

Fix the selected families in existing code; do not add suppressions or change
the analyzer pin.

| Check | Findings / rows | Files (baseline rows) | Approach |
|---|---:|---|---|
| `bugprone-use-after-move` | 33 / 7 | `include/nexigen/com/event/event.hpp`, `com/pubsub/{publisher,subscriber,variable_publisher,variable_subscriber}.hpp`, `tests/tracing/{sinks,trace_daemon}_test.cpp` | Make ownership transfer explicit; do not inspect moved-from state on error/fallback paths; preserve move/copy semantics and allocation-free hot paths. |
| `bugprone-suspicious-stringview-data-usage` | 14 / 8 | `logging/log_service_shape.hpp`, `phm/recovery.hpp`, `sm/{state_publication,transition_preparation}.hpp`, `src/sm/{root_lifecycle,state_manager}.cpp`, `tests/recorder/video_drain_test.cpp`, `tools/nexigen-sm/main.cpp` | Use range-aware `string_view`/`string` APIs instead of `data()` where NUL termination or pointer-only API is assumed; preserve lifetimes and diagnostics text. |
| `bugprone-integer-division` | 10 / 4 | `tests/com/latency_test.cpp`, `tests/logging/latency_test.cpp`, `tests/tracing/{iceoryx2_trace_sink,latency}_test.cpp` | Cast to floating point before division where a fractional ratio is intended, or make integer division explicit; keep assertions semantically equivalent. |
| `performance-move-const-arg` | 9 / 9 | `include/nexigen/hw/can/com/can_publisher.hpp`, `phm/recovery.hpp`, `sm/{state_publication,transition_preparation}.hpp`, `src/com/schema/schema_publisher.cpp`, `src/exec/control/control_host_com.cpp`, `src/sm/state_manager.cpp`, `tests/core/core_test.cpp`, `tests/tools/phmd_safety_loop_helper.cpp` | Drop redundant `std::move` on const/scalar arguments; no semantic change. |
| `bugprone-suspicious-memory-comparison` | 4 / 3 | `tests/tracing/{attributes,span_record,tracer_provider}_test.cpp` | Compare fields or explicitly safe byte representation after initialization; preserve assertion intent. |

After real fixes, run the pinned analyzer (`clang-tidy==19.1.0.1` in
`.venv-tidy`; the system `clang-tidy` 21.1.8 does not match the pin) over
`build-tidy` with `--scope all` and `--write-baseline`. Target baseline:
**133 rows / 410 findings** (164/480 minus 31/70). **Post-archive amendment:**
actual honest residual is 143 rows / 450 findings; see
[amendment.md](amendment.md). If a selected finding is a
confirmed false positive where any code change would obscure intent, keep its
row, record the site and rationale in the change/CHANGELOG, and never add
`NOLINT` or grow the baseline. Verify `check_tidy.py --self-test` and
`tests/quality/tidy_gate_test.py` still pass.

## Verification

- `openspec validate quick-hygiene-closeout --strict` (skip_specs).
- `python3 cmake/gen_scenario_map.py --self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` (173 bindings,
  3.98 %, module shares unchanged); annotation lines 173; `scenario-map.tsv`
  173 data rows.
- `python3 cmake/check_ratchet.py --root .` (59 gates accepted; no floor or
  target changed; five achieved rows dateless).
- Pinned tidy: `scripts/validate.sh --tier tidy --j 64` with
  `NEXIGEN_CLANG_TIDY=.venv-tidy/bin/clang-tidy` (or direct
  `check_tidy.py --build-dir build-tidy --scope all --clang-tidy
  .venv-tidy/bin/clang-tidy --write-baseline` then check mode), baseline
  133 rows / 410 findings or documented honest residual; **post-archive
  amendment:** actual honest residual is 143 rows / 450 findings, see
  [amendment.md](amendment.md).
- `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`.
- Affected unit suites (com/event, hw/can, logging, phm, sm, exec, recorder,
  tracing, core, tools smoke) in a configured build.
- Canonical coverage tiers sequentially with `-j 64` (`scripts/validate.sh
  --tier coverage`, `--tier coverage-com`) and full sequential eight-cell
  `scripts/run-test-matrix.sh -j 64`, zero failures, existing named skips
  only; no coverage floor/exclusion changes.
- Archive and refresh facts: `python3 cmake/check_architecture_docs.py --root
  . --write` (twice clean), `--check-change-facts` for archived change;
  expected facts: only `archived_changes` 343 → 344; ADRs stay 64.
