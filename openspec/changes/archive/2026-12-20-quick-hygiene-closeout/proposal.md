# Proposal

## Why

After `scenario-traceability-wave1`, `compile-surface-wave5` and
`coverage-debt-wave3`, the repository is green, but four small items keep
showing up in reviews and reports without adding value. Closing them now
removes noise and records the intentional residual floors once, so later waves
do not re-litigate them.

Baseline on clean `HEAD 149f55f` (2026-12-20, after `compile-surface-wave5`):

- Facts: 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`,
  20 CLI tools, 198 capabilities, 1 524 requirements, 4 348 scenarios,
  64 ADRs, 343 archived changes; no active changes.
- **Duplicate scenario annotations.** `tests/` contains **177** `@scenario`
  annotation lines but only **173** unique `(capability, scenario)` bindings.
  Four pairs are annotated twice in different tests; the generator silently
  deduplicates them, so `quality/scenario-map.tsv` points at only one of the
  two sites and the extra line is pure noise.
- **Stale dates on achieved ratchet rows.** Five rows whose `floor == target`
  still carry `2027-03-31` as `target_date`: `coverage.total -`,
  `coverage.total com`, `mutation.score core`, `mutation.score chrono` and
  `mutation.score com`. Other achieved rows are already dateless; the dates
  make settled floors look like open work. No floor, target or ADR needs to
  change.
- **Scattered and stale residual prose.** `docs/project-overview-rus.md` still
  calls the compile-surface remainder "тяжёлые support-заголовки для будущей
  волны", `docs/project-brief.md` still describes wave 3's "следующий тяжёлый
  слой" before recounting waves 4–5, and there is no single "accepted residual
  floors" list. The real accepted remainder is: 2 public headers with closure
  >50 (`app/application_events.hpp` 55, `logging/iceoryx2_logger.hpp` 64),
  8 intentional JSON direct carriers / 10 reachable public headers (1.8 %),
  `telemetry_core_impl.hpp` closure 74 (template-bound providers),
  `application_impl_definitions.hpp` 98, synchro supports 87/76/85, exec
  supports 17/20, and the classified defensive lines `com` 70 / `app` 48.
- **Tidy quick slice.** `cmake/tidy-baseline.tsv` has **164 rows / 480
  findings**. Five correctness/performance families form a bounded, high-value
  slice of **31 rows / 70 findings**:
  - `bugprone-use-after-move` — 33 findings / 7 rows;
  - `bugprone-suspicious-stringview-data-usage` — 14 / 8;
  - `bugprone-integer-division` — 10 / 4;
  - `performance-move-const-arg` — 9 / 9;
  - `bugprone-suspicious-memory-comparison` — 4 / 3.

## What Changes

- **Remove the four duplicate `@scenario` annotation lines** while keeping
  the surrounding assertions untouched, leaving one canonical annotation per
  pair:
  - `synchro/consumer#Epoch change resynchronizes`: keep
    `tests/synchro/schedule_tracker_test.cpp` (direct `resync`/`epoch_changed`
    assertions), remove the duplicate line in
    `tests/synchro/integration_test.cpp`;
  - `synchro/protocol#Past target is realigned` and
    `synchro/protocol#Past target is rejected`: keep the direct
    `resolve_start` assertions in `tests/synchro/schedule_tracker_test.cpp`,
    remove the duplicate annotation lines in `tests/synchro/generator_test.cpp`
    (the generator assertions stay);
  - `synchro/protocol#Transport failure preserves the transport cause`: keep
    the direct error-model assertion in `tests/synchro/protocol_test.cpp`,
    remove the duplicate annotation line in `tests/synchro/generator_test.cpp`
    (the transport-failure assertions stay).
  Regenerate `quality/scenario-map.tsv`; unique bindings remain **173 /
  4 348 = 3.98 %**. Do not change the generator or its deduplication behavior.
- **Remove the target date from the five achieved ratchet rows** whose
  `floor == target` (set `target_date` to `-`). Keep all 59 gates, floors,
  targets and ADR references byte-identical otherwise; the three
  `traceability.scenario` rows keep their date because target 100 % is above
  floor. Clarify the rule in `docs/agents/quality-gates.md`: rows whose target
  equals the floor use `-`.
- **Document accepted residual floors once** in
  `docs/agents/quality-gates.md` (new subsection "Accepted residual floors"
  under the ratchet), citing ADR 0062/0063/0065:
  - 2 public headers >50 closure and why they were rejected for splitting;
  - 8 JSON direct carriers / 10 reachable public headers / 1.8 % reach;
  - measured compile-surface floors `telemetry_core_impl` 74,
    `application_impl_definitions` 98, `application_impl_state` 36, synchro
    supports 87/76/85, exec supports 17/20;
  - classified defensive coverage lines `com` 70 / `app` 48 and the unchanged
    7 files / 14 lines exclusion table;
  - rule: revisit only when a new deterministic fault-injection seam or a
    stable measured compile-time win appears; do not chase 100 % coverage or
    zero closure for their own sake, and do not lower floors or widen
    exclusions.
  Update stale residual prose in `docs/project-overview-rus.md`,
  `docs/project-brief.md`, `docs/project-overview.md` (if affected) and
  `docs/architecture.md` to point at the actual accepted floors instead of
  "future wave" wording. Regenerate the paired Russian `.doc`. No new ADR:
  no threshold, budget or decision policy changes; the accepted floors are
  existing decisions in ADR 0062/0063/0065.
- **Fix the five tidy families (31 rows / 70 findings) and shrink the
  baseline**:
  - `bugprone-use-after-move` in `com` event/pubsub headers and tracing tests:
    remove moved-from uses / make move transfer explicit without changing
    ownership, hot-path allocation or public API;
  - `bugprone-suspicious-stringview-data-usage`: stop passing
    `string_view::data()` where a NUL-terminated/pointer-only API is assumed;
    use range-aware `string_view`/`string` forms and preserve lifetimes;
  - `bugprone-integer-division`: cast to floating point before division in
    latency/tracing/com tests or make integer intent explicit, preserving
    assertion semantics;
  - `performance-move-const-arg`: drop redundant `std::move` on const/scalar
    arguments;
  - `bugprone-suspicious-memory-comparison`: replace `memcmp`-style struct
    comparisons in tracing tests with field/byte-safe comparisons after
    initialization.
  Update `cmake/tidy-baseline.tsv` only through a real pinned-analyzer run
  (`--write-baseline`) to **133 rows / 410 findings** (or record the exact
  honest residual if a confirmed false positive must stay). **Post-archive
  amendment:** actual honest residual is 143 rows / 450 findings; see
  [amendment.md](amendment.md). Do not add
  `NOLINT`, suppressions, exclusions or new checks; do not touch the pin.
  Update the tidy counts in `docs/project-overview-rus.md` and the
  `quality/tidy-baseline` note in `quality/traceability.tsv`.

## Capabilities

### Modified Capabilities

None. The change removes duplicate test annotations, cleans metadata/dates,
updates documentation and fixes internal tidy findings while preserving
documented behavior and public API. No OpenSpec requirement or scenario
changes, so `.openspec.yaml` sets `skip_specs: true`.

## Impact

- **Files:**
  - tests: `tests/synchro/integration_test.cpp`,
    `tests/synchro/schedule_tracker_test.cpp`,
    `tests/synchro/generator_test.cpp`, `tests/synchro/protocol_test.cpp`,
    plus files carrying the selected tidy findings (`include/nexigen/com/**`,
    `include/nexigen/hw/can/com/can_publisher.hpp`,
    `include/nexigen/logging/log_service_shape.hpp`,
    `include/nexigen/phm/recovery.hpp`,
    `include/nexigen/sm/{state_publication,transition_preparation}.hpp`,
    `src/{com,exec,sm}/...`, affected `tests/**`, `tools/nexigen-sm/main.cpp`);
  - quality metadata: `quality/ratchet.tsv`, `quality/scenario-map.tsv`,
    `cmake/tidy-baseline.tsv`, `quality/traceability.tsv`;
  - docs: `docs/agents/quality-gates.md`, `docs/project-overview-rus.md`
    (+ `.doc`), `docs/project-overview.md`, `docs/project-brief.md`,
    `docs/architecture.md`, `CHANGELOG.md`.
- **No production feature/API/behavior change:** no new headers, `.cpp`,
  modules, targets, edges, specs, ADRs, exclusions, packaging rows or
  threshold changes.
- **Gates:** `gen_scenario_map.py --self-test` / `--root . --check`,
  `check_ratchet.py --root .`, `check_tidy.py --self-test`,
  `tests/quality/tidy_gate_test.py`, `check_architecture_docs.py --root .`,
  `check_docs_links.py --root .`, `check_traceability.py`,
  `check_vocabulary.py`, `check_complexity.py --threshold 15`,
  `scripts/run-quality-gates.sh`, `openspec validate
  quick-hygiene-closeout --strict`, affected unit suites, pinned tidy tier,
  canonical coverage tiers sequentially (`-j 64`) and the full sequential
  eight-cell `scripts/run-test-matrix.sh -j 64`.
- **Expected facts after archive (baseline current):** modules 19, headers 620
  (567 public + 53 detail), `source_cpp` 249, CLI tools 20, capabilities 198,
  requirements 1 524, scenarios 4 348, ADRs 64 unchanged; archived changes
  343 → 344.
