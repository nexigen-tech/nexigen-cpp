# Design

## Context

See `proposal.md` — Why. Baseline on clean `HEAD d157e5a2`
(`retire-low-risk-public-surface`, ADR 0130):

- facts: 19 modules, 551 headers (497 public + 54 detail), 283 `source_cpp`,
  23 CLI, 248 capabilities, 1 932 requirements, 5 918 scenarios, 129 ADRs,
  421 archived changes; `public-surface.tsv` 3 rows; `com-groups.tsv` 65 rows
  (33 vocabulary, 32 transport); definitions-support 12 rows (4 `both`, 8
  `com_only`); JSON-free 219; closure-budget 40 rows; header-size 0 rows;
  `build-budget`: `public_headers 497`, `header_ratio 0.9521072796934866`
  (497/522), `json_reach_share 1.4` (7/497), `json_direct_carriers 6`,
  `header_closure_over_50 2`; scenario map 4 039/5 918 = 68.25 % (critical
  100 %, standard 54.01 %, low 18.58 %), 248 risk rows, 70 ratchet gates;
  matrix 8/8 PASS (189 COM-free / 339 COM tests), wall sum 1 171 s; docs links
  345 active documents;
- `com/error_mapping.hpp` is 240 lines of declaration-only
  `nexigen::com::detail::map_error` overloads over `<iox2/iceoryx2.hpp>`,
  included by 11 public COM adapter headers and tests; all 27 mapping
  definitions live in `src/com/pubsub/error_mapping.cpp`; all 27 `iox2` error
  enums are scoped enums with fixed `std::uint8_t` underlying types in the
  pinned iceoryx2;
- `core/int128.hpp` is 186 lines in `nexigen::core::detail` (portable
  `int128`/`uint128`, `make_u128`, `multiply_u64`, `shift_right_u128`,
  `divide_u128_u64`, `mul_shift_i64`, `mul_shift_i64_signed`); only chrono
  consumers use it via `chrono/domain_map.hpp` (95 lines, `nexigen::chrono`
  Q32 maps) and chrono `.cpp`/tests; `chrono/domain_coefficient.hpp` already
  includes `domain_map.hpp` and is the public behavior entity for the maps;
- `core/json_field.hpp` is 694 lines in `nexigen::core::detail` mixing field
  readers and nested `json_schema` descriptors/runtime declarations; included
  by ~120 files including ten generated owner declaration/unit pairs, with
  definitions once in `src/core/json_field.cpp`; it is one of the six direct
  JSON-carrier public headers and cannot move to `core/detail` (rule 3.5
  forbids growth, rule 3.4 requires shared utilities in named namespaces);
- the two closure >50 public headers (`app/application_events.hpp`,
  `logging/iceoryx2_logger.hpp`) remain 2 after this change; strict 10/10 on
  the public-surface criterion still needs a separate closure wave, so lowering
  `header_closure_over_50` below 2 is a non-goal.

## Goals / Non-Goals

**Goals:**

- Retire all three rows from `cmake/public-surface.tsv` (3 → 0) with no new
  public header, detail header, source unit, module, target, link edge or
  compatibility shim.
- Retire `com/error_mapping.hpp` by folding its declarations into the existing
  `com/pubsub/error.hpp` without changing the header's vocabulary/JSON-free
  include profile, definitions, mapping behavior or public COM adapter APIs.
- Retire `core/int128.hpp` and `chrono/domain_map.hpp` by consolidating the
  inline helpers and map functions into existing `chrono/domain_coefficient.hpp`
  while preserving hot-path inline arithmetic and exact saturation/behavior.
- Promote the shared JSON helpers/schema runtime from `nexigen::core::detail`
  to named namespaces `nexigen::core::json_field` / `nexigen::core::json_schema`
  in the existing installed `core/json_field.hpp`, preserving behavior,
  layout, generated outputs, profiles and JSON budgets.
- Lower shrink-only ceilings to measured values (494 public headers,
  494/522 = 0.946360153256705, 548 total / 494 public / 54 detail), update
  registries/specs/docs/tests/facts, add capability/ADR 0131, and verify
  sequentially.

**Non-Goals:**

- No work on the two closure >50 headers or lowering
  `header_closure_over_50`; the ceiling stays 2 in this change.
- No runtime/API behavior, schema, example, config-api, platform-contract,
  diagnostic, latency or memory-layout change; no new atomic/concurrency code
  (`alignas`, shard sizing, `std::memory_order` untouched).
- No weakening/raising of any ceiling, floor, baseline or ratchet; no new
  public/detail/support header or source unit; no `core/detail` exception.
- No historical ADR/archive rewrite; no active change outside this artifact.

## Decisions

### D1 — Fold COM error mapping declarations into `com/pubsub/error.hpp`

Delete `include/nexigen/com/error_mapping.hpp`. Add to existing
`include/nexigen/com/pubsub/error.hpp`:

- forward declarations for the 27 pinned iceoryx2 error enums in their exact
  namespaces (`iox2::...` and `iox2::bb::SemanticStringError`) with fixed
  `: std::uint8_t` underlying types; and
- the 27 `[[nodiscard]] Error map_error(...) noexcept` declarations inside
  `namespace nexigen::com::detail` (Doxygen comments preserved).

Keep `<nexigen/com/pubsub/error.hpp>` free of `<iox2/iceoryx2.hpp>` and
`<nlohmann/json.hpp>`: no new include is added to the vocabulary header, and
all 11 adapter headers already include both `<iox2/iceoryx2.hpp>` and
`<nexigen/com/pubsub/error.hpp>`. Remove `#include
<nexigen/com/error_mapping.hpp>` from those adapters; `src/com/pubsub/
error_mapping.cpp` includes `error.hpp`; tests/support that need enum values
include `<iox2/iceoryx2.hpp>` explicitly and `<nexigen/com/pubsub/error.hpp>`.
`error.hpp` contains public declarations (`Error`, `Result`, `Status`) backed
by other public COM headers under `check_public_surface`'s same-module rule,
so the detail block requires no row. `src/com/CMakeLists.txt` drops the old
header; `cmake/com-groups.tsv` drops its transport row (65 → 64: 33
vocabulary, 31 transport); `cmake/public-surface.tsv` drops its row. The
definitions stay in the existing compiled unit, preserving `source_cpp` 283
and the out-of-line cold mapping. Risk: forward declarations couple the
vocabulary header to upstream enum declarations; the pinned iceoryx2 version
and standalone compile/error_mapping tests catch drift immediately.

### D2 — Consolidate 128-bit helpers and maps into `chrono/domain_coefficient.hpp`

Delete `include/nexigen/core/int128.hpp` and
`include/nexigen/chrono/domain_map.hpp`. In existing
`include/nexigen/chrono/domain_coefficient.hpp`:

- add the portable `uint128`/`int128` types and six helpers (`make_u128`,
  `multiply_u64`, `shift_right_u128`, `divide_u128_u64`, `mul_shift_i64`,
  `mul_shift_i64_signed`) in `namespace nexigen::chrono::detail`, preserving
  the `__SIZEOF_INT128__` fast path, fallback loops and clamping exactly;
- add `domain_scale_shift`, `map_forward`, `map_reverse`,
  `reciprocal_scale_q32` and `scale_moved_ppm` in `namespace nexigen::chrono`
  before `DomainCoefficient`; remove the old `core/int128.hpp` and
  `chrono/domain_map.hpp` includes (the header keeps only its existing standard
  includes); keep size <1 000 lines (estimated ~430 lines).

Update consumers: `src/chrono/{kalman2,time_base_device,
time_base_host_domain,time_base_estimator}.cpp`, `include/nexigen/chrono/
time_base_estimator.hpp`, `src/recorder/time_base_resolver.cpp`, chrono test
support/source, and any tests including `domain_map.hpp`, replacing
`nexigen::core::detail::*` with `nexigen::chrono::detail::*` and
`chrono/domain_map.hpp` with `chrono/domain_coefficient.hpp`. Remove both
headers from `src/core/CMakeLists.txt` / `src/chrono/CMakeLists.txt` public
`FILE_SET` lists. `domain_coefficient.hpp` contains a `chrono::detail` block
but also its public `DomainCoefficient` declarations (backed by other public
headers such as `time_base_client.hpp`/`time_base_estimator.hpp`/
`wire_types.hpp`), so `check_public_surface` accepts it without a row. No
public/detail header split and no `core/detail` baseline row are added; the
hot-path map functions stay inline in the same header and call sites.

### D3 — Promote JSON field/schema helpers to named core namespaces

Keep `include/nexigen/core/json_field.hpp` installed at the same path and
remove `namespace nexigen::core::detail` entirely:

- field-extraction helpers (`read_string`, `read_bool`, `to_signed`/
  `to_unsigned`, `read_*`, `collect_*`, fixed-string/bytes) live in named
  `namespace nexigen::core::json_field`;
- JSON-schema runtime declarations (`kNoIndex`/flags/types, `LiteralKind`,
  `LiteralDescriptor`, `PropertyDescriptor`, `NodeDescriptor`,
  `SchemaDescriptor`, `ValidationFailure`, `validate_descriptor`,
  `normalize_lowercase_path`) live in named
  `namespace nexigen::core::json_schema`;
- definitions in `src/core/json_field.cpp` open
  `namespace nexigen::core::json_schema`; no function bodies move.

This follows rule 3.4 (shared utilities use named namespaces) and rule 3.5
(new shared utilities start public; `core/detail` may not grow): the existing
installed header no longer has a detail namespace, so `check_public_surface`
treats its declarations as public API by construction and no row is needed.
The header stays below 1 000 lines (baseline 694), one of six direct JSON
carriers and one
of seven public headers reaching the parser; JSON budgets stay 1.4 % (7/494),
direct 6, JSON-free 219.

Migration is mechanical but broad: replace `nexigen::core::detail::read_*`/
`to_*`/`collect_*` and `core::detail::` unqualified imports with
`nexigen::core::json_field::` across `include/`, `src/`, `tests/`, `tools/`,
`examples/`, `benchmarks/`; replace
`::nexigen::core::detail::json_schema::*` with
`::nexigen::core::json_schema::*` in
`cmake/json_contract_model.py` (`PRODUCTION_*` constants),
`cmake/json_contract_render.py` (header/unit aliases), `tests/core/
json_schema_runtime_test.cpp`, and all quality/engine tests; never rewrite
historical ADR/archive text (except a new correction only if needed). Run
`python3 cmake/generate_json_schema_contracts.py --root . --write` and
`--check` to regenerate all ten `generated/json_schema_validation.{hpp,cpp}`
pairs and the production manifest v3; verify generated header/unit totals
(390/5 426 lines, ceilings 800/8 000), engine copies 0, 28 schemas, 24
validators/26 profiles/1 normalizer/9 owners, and unchanged acceptance/parity/
diagnostics/layout/noexcept behavior. Update `check_json_field_vocabulary.py`
docstrings/messages and `openspec/config.yaml`, active docs/specs/glossaries
and CHANGELOG. The public API source migration is namespace-only for
`core::json_field`/`core::json_schema`; no shim is added.

### D4 — Zero-row public surface and exact ceiling lowering

- `cmake/public-surface.tsv` keeps only the `# header\tmodule\treason\tdeadline`
  header (0 rows). Delete all three rows:
  `com/error_mapping.hpp`, `core/int128.hpp`, `core/json_field.hpp`.
- `quality/build-budget.tsv`: `public_headers` value/target `494`; `header_ratio`
  value/target `494/522 = 0.946360153256705` (displayed 0.946); both cite
  `0131-close-public-surface-exceptions.md`. Keep `json_reach_share 1.4`,
  `json_direct_carriers 6`, `header_closure_over_50 2`, and all other rows
  unchanged; `check_build_budget.py` must report 494 public headers, ratio
  0.946 (494/522), JSON reach 1.4 % (7 of 494 headers), direct 6 of 494
  headers and 2 closures over 50.
- `cmake/com-groups.tsv` loses `com/error_mapping.hpp` (64 rows: 33 vocabulary,
  31 transport); `cmake/definitions-support.tsv` stays 12 (4 `both`, 8
  `com_only`), JSON-free stays 219, closure-budget stays 40, header-size stays 0.
- Authoritative specs: modify `quality/public-surface` scenario to "at most
  494 (at least 83 removals/consolidations)"; modify `app/compile-surface`
  policy scenario ceiling from 497 to 494; modify `core/serialization`
  vocabulary requirement/scenario to `nexigen::core::json_field` (keeping the
  requirement body <=500 characters); modify JSON-schema capability
  requirements that name `nexigen::core::detail::json_schema` to
  `nexigen::core::json_schema` and generated alias references. Do not rewrite
  historical ADRs/archives.
- Active docs/tests/config: update `openspec/config.yaml` (current ceiling 494,
  ADR 0131 summary), `AGENTS.md`, `README.md`, `TODO.md` if current claims,
  `docs/agents/{quality-gates,architecture-rules,config-api,json-schemas,
  json-schema-production-validation,json-schema-enforcement,
  json-schema-conformance,validated-logger-config,logging-config-api,
  metrics-config-api,tracing-config-api,chrono-config-api,com-spool-config-api,
  app-settings-validation}.md`, `docs/architecture.md`, project brief/overview
  (including Russian `.doc` if applicable), `GLOSSARY*.md`, `CHANGELOG.md`.
  Sweep active tests for current 497/551/54/3-row/0.952/65/1.4%-of-497
  assertions; update JSON schema generated alias assertions and namespace
  references; keep historical ADR/archive facts frozen.

### D5 — Capability, tests, records and verification

Add capability `quality/public-surface-exception-closure` (5 requirements /
20 scenarios, standard tier floor 100.0) and
`tests/quality/public_surface_exception_closure_test.py` (<=500 lines, exactly
20 `@scenario quality/public-surface-exception-closure#...` annotations;
registered as `nexigen_public_surface_exception_closure_test` in both Python
branches of `tests/CMakeLists.txt`, labels quality, timeout 120, skip-77).
Tests cover D1–D4 positive assertions, old paths absent/no stale references,
error header light include profile/backed detail block, chrono math/map
behavior, named JSON namespaces and regenerated outputs, 0-row registry,
494/548/54 facts, exact ratio, low-level gates, negative fixtures for stale/
missing registry rows, updated active tests, docs/ADR 0131 and final
verification/closeout.

Add ADR `docs/adr/0131-close-public-surface-exceptions.md` (Accepted,
2026-12-28), its README row, CHANGELOG entry, traceability row
(`quality/public-surface-exception-closure` bound to new test+schema gates) and
risk row (`standard`, `100.0`, measured 20/20). After implementation/archive:
facts 19 modules, 548 headers (494 public + 54 detail), 283 `source_cpp`, 23
CLI, 249 capabilities, 1 937 requirements, 5 938 scenarios, 130 ADRs, 422
archived changes; regenerate scenario map/floors via
`gen_scenario_map.py --update-floors`, run `check_architecture_docs --write`,
`check_quality_gates_docs --write`, strict OpenSpec validation and one-pass
ledger closeout via `record_archive_fact_corrections.py --write --successor
close-public-surface-exceptions --date 2026-12-28` (no duplicate keys, archive
bytes unchanged). Final sequential suite: static gates, targeted
com/chrono/core/json-schema/packaging/quality tests, CI tier, both coverage
tiers and canonical eight-cell Debug/Release/TSan/ASan × COM/COM-free matrix
with `-j 64` one run at a time, then `graphify update .`.

## Risks / Trade-offs

- **Iceoryx2 enum forward declarations**: all 27 are fixed-`uint8_t` scoped
  enums in the pinned dependency; if upstream changes an underlying type or
  namespace, `error.hpp`/COM builds fail at compile. Mitigate with explicit
  forward-declaration block tests, standalone header compile/packaging smoke
  and `check_com_dependencies`/`check_json_free`; never add the heavy iox2
  include to the vocabulary header.
- **JSON namespace migration breadth**: ~120 include users and ~82 call-site
  files can miss a `core::detail` reference; compile all configurations and
  add capability assertions that no active source/test references the old
  namespaces, plus regenerate all ten owner pairs deterministically. Keep
  `ValidationFailure` layout and first-failure diagnostics byte-identical
  through the existing parity/conformance suites.
- **Consolidated header size/closure**: `domain_coefficient.hpp` grows to
  ~430 lines (<1 000), `error.hpp` to ~430 lines (<1 000) and
  `json_field.hpp` stays below 1 000 (baseline 694); re-run header-size/
  closure/detail-privacy gates and all compile-surface budgets, never raising a
  ceiling. If a local closure
  budget feels tight, remove includes rather than raise the budget (existing
  measured closures are well below budgets; only error/domain JSON include
  graph may shrink).
- **Public surface checker detail heuristic**: both `error.hpp` and
  `domain_coefficient.hpp` retain public declarations backed by other same-
  module headers (`Result`/`Status`/`Error`, `DomainCoefficient`) so
  `check_public_surface` accepts them without rows; verify `--report` and
  negative fixtures. `json_field.hpp` has no detail namespace, so it is
  accepted as public API by construction.
- **Hardcoded current counts**: many active quality tests/docs assert
  497/551/54/3 rows/0.952/65; sweep all via grep and update to
  494/548/54/0/0.946/64 only for current claims, leaving historical ADRs and
  archived changes untouched. Keep old capability spec records as historical
  snapshots (same pattern as prior surface waves).
- **Strict 10/10 not yet complete**: `header_closure_over_50` remains 2; do
  not lower the closure ceiling in this change. Follow-up closure wave remains
  required for the final criterion point.

## Rejected alternatives

- **Move `core/json_field.hpp` into `core/detail/`**: forbidden by rule 3.5
  (`core/detail` may not grow) and cross-module detail privacy; logging/detail,
  generated owner units and many module sources need it; it would also require
  an inadmissible detail/count baseline or installed-support exception.
- **Add a new public `core/json_field.hpp`/runtime wrapper header**: violates
  net-zero-or-smaller public surface and creates another exception; keeping the
  existing header and promoting named namespaces is the smallest surface move.
- **Rename detail helpers to a public namespace under a new name in a new
  header**: duplicates ownership and breaks the single-definition-site rule;
  `json_field.hpp` is already the canonical single location.
- **Leave `error_mapping.hpp` public and move its mapping definitions inline**:
  preserves the row and bloats 11 adapter headers; keeping declarations in the
  existing error vocabulary header with out-of-line definitions meets the
  single public-surface goal while preserving the vocabulary include profile.
- **Move `core/int128.hpp` to `chrono/detail/` and let `domain_map.hpp` include
  it**: public headers may not include their own module detail, and `core/detail`
  may not grow; merging into the existing `DomainCoefficient` public header
  keeps inline math and avoids new headers.
- **Lower `header_closure_over_50` to 0 or touch `application_events.hpp`/
  `iceoryx2_logger.hpp` here**: both remain >50; mixing closure redesign with
  surface retirement expands risk and would fail the measured ceiling. Keep the
  separate closure wave.

## Migration and verification

1. Apply D1–D3 headers/consumer edits and generator regeneration; run targeted
   com/chrono/core/json-schema/packaging builds and tests; verify no old include
   paths/namespaces remain in active sources.
2. Apply D4 budget/registry/spec/docs/tests/facts updates; run all fast static
   gates and negative fixtures; verify exact 494/548/54/0 rows/spec consistency.
3. Add capability test/CTest, ADR 0131, traceability/risk records; run strict
   OpenSpec validation and `check_architecture_docs --check-change-facts`.
4. Run sequential `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier
   ci --j 64`, coverage tiers, canonical eight-cell
   `scripts/run-test-matrix.sh -j 64`; archive this change, run the one-pass
   archive-fact corrections helper with successor
   `close-public-surface-exceptions`/date 2026-12-28, regenerate scenario
   map/floors/facts/quality summary, and confirm clean final tree. No runtime
   behavior, schema, contract or hot-path change.
