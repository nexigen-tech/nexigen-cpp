# Proposal

## Why

`cmake/public-surface.tsv` still carries the three structural detail-namespace
exceptions that block a zero-row public-surface registry and strict 10/10 on the
public-surface criterion (deadline 2027-03-31 on all three):

- `com/error_mapping.hpp` (240 lines) declares 27 `com::detail::map_error`
  overloads over `<iox2/iceoryx2.hpp>` and is included by 11 public COM adapter
  headers whose inline/template bodies map transport errors; definitions already
  live in `src/com/pubsub/error_mapping.cpp`.
- `core/int128.hpp` (186 lines) holds portable 64×64→128 and 128/64 helpers
  used inline by `chrono/domain_map.hpp` and the chrono time-base math;
  `chrono/domain_map.hpp` (95 lines) holds the Q32 anchored map helpers consumed
  by `DomainCoefficient` and its users.
- `core/json_field.hpp` (694 lines) is the single cold-path field-extraction
  vocabulary plus the shared JSON-schema runtime declarations used by ~120
  files, including ten generated owner header/unit pairs; its helpers live in
  `nexigen::core::detail`, the only remaining public-path header that still
  requires an exception for a named detail namespace.

These are real coupling points, not stray files, so the change retires them by
their actual architectural seams rather than by weakening the gate:

- fold the COM mapper declarations into the existing `com/pubsub/error.hpp`
  vocabulary header, keeping definitions compiled and the header free of
  iox2/JSON includes;
- consolidate the chrono-only 128-bit helpers and domain maps into the existing
  `chrono/domain_coefficient.hpp` public header;
- promote the shared JSON helpers and runtime from the detail namespace to
  named core namespaces `nexigen::core::json_field` and
  `nexigen::core::json_schema` in the existing installed
  `core/json_field.hpp` header (rule 3.4/3.5: shared utilities are named/public,
  not nested `detail`).

The result is `public-surface.tsv` with **zero data rows** (3 → 0),
`public_headers` **497 → 494**, `header_ratio` **497/522 → 494/522 =
0.946360153256705**, headers **551 → 548** (494 public + 54 detail), and
`com-groups.tsv` **65 → 64**, without adding a public header, detail header,
source unit, module, target or link edge. JSON reach remains 1.4 % (7/494),
`json_direct_carriers` 6, `header_closure_over_50` 2, JSON-free 219, closure
budget 40, header-size 0 and definitions-support 12. The two closure >50
headers (`app/application_events.hpp`, `logging/iceoryx2_logger.hpp`) remain
outside this change because the request targets the three public-surface rows;
they stay explicit follow-up work for a final strict-10/10 closure.

## What Changes

- **Retire `com/error_mapping.hpp` into `com/pubsub/error.hpp`.** Delete the
  header; add the 27 `com::detail::map_error` declarations and forward
  declarations for the 27 `iox2` error enums (all fixed-underlying-type scoped
  enums, matching the pinned iceoryx2) to the existing vocabulary header
  `include/nexigen/com/pubsub/error.hpp`. Keep all definitions in
  `src/com/pubsub/error_mapping.cpp`; remove the old include from the 11 public
  adapters (they already include `error.hpp`), update tests/support includes and
  add explicit `<iox2/iceoryx2.hpp>` where a test needs the enum values. Remove
  the old row from `cmake/public-surface.tsv`, `cmake/com-groups.tsv` (65 → 64:
  33 vocabulary, 31 transport), and `src/com/CMakeLists.txt`. `error.hpp`
  remains vocabulary/JSON-free with no iox2/JSON include closure.
- **Consolidate chrono math into `chrono/domain_coefficient.hpp`.** Delete
  `include/nexigen/core/int128.hpp` and `include/nexigen/chrono/domain_map.hpp`.
  Move the portable `uint128`/`int128` types and helpers into
  `nexigen::chrono::detail` inside `domain_coefficient.hpp`; move the existing
  public `domain_scale_shift`, `map_forward`, `map_reverse`,
  `reciprocal_scale_q32` and `scale_moved_ppm` definitions into the same header
  in `nexigen::chrono` before `DomainCoefficient`. Update chrono source/tests
  and recorder/time-base consumers to include the owning header and use the
  chrono detail namespace; remove both headers from their CMake public header
  lists and the `core/int128.hpp` row from `public-surface.tsv`. Keep all
  arithmetic inline and behavior identical.
- **Promote JSON helpers and schema runtime to named core namespaces.** Keep
  `include/nexigen/core/json_field.hpp` as the existing installed header; replace
  `namespace nexigen::core::detail` with named
  `namespace nexigen::core::json_field` for field readers and
  `namespace nexigen::core::json_schema` for descriptor/runtime declarations.
  Update every in-repo field-reader call site/tests/tools/examples (from
  `core::detail::` to `core::json_field::`), the shared runtime definitions in
  `src/core/json_field.cpp` (to `core::json_schema`), the generator constants in
  `cmake/json_contract_model.py`/`render.py`, and regenerate all ten owner
  header/unit pairs plus production manifest with
  `generate_json_schema_contracts.py --write`; update runtime/ownership/compiled-
  data/contract tests and `check_json_field_vocabulary.py` messages. Remove the
  now-obsolete `core/json_field.hpp` row from `public-surface.tsv`; no header
  move, new header or `core/detail` exception is introduced.
- **Lower shrink-only public ceilings and sync authoritative specs/docs.**
  `cmake/public-surface.tsv` becomes header-only (0 rows). Lower
  `quality/build-budget.tsv` `public_headers` to 494 and `header_ratio` to
  `494/522 = 0.946360153256705` with ADR 0131; keep JSON reach 1.4 % (7/494),
  direct 6, closure >50 2, JSON-free 219, closure budget 40 and header-size 0.
  Update `quality/public-surface` scenario to at most 494 (at least 83
  removals/consolidations), `app/compile-surface` ceiling to 494,
  `core/serialization` shared-vocabulary namespace, and the JSON-schema
  capability specs to `nexigen::core::json_schema`. Update active docs/config/
  rules/glossaries/CHANGELOG and all active tests hardcoding 497/551/3 rows/
  0.952/65/1.4 %-of-497; keep historical ADRs/archives frozen.
- **Records and verification.** Add capability
  `quality/public-surface-exception-closure` (5 requirements / 20 scenarios),
  `tests/quality/public_surface_exception_closure_test.py` (<=500 lines, 20
  scenario annotations, both CTest Python branches), ADR 0131 and its README
  row, traceability/risk/scenario-map/fact updates and single-pass archive-fact
  closeout. Facts after archive: modules 19, headers 548 (494 public + 54
  detail), `source_cpp` 283, CLI 23, capabilities 249, requirements 1 937,
  scenarios 5 938, ADRs 130, archived changes 422.

## Capabilities

### New Capabilities

- `quality/public-surface-exception-closure`: retirement of the three
  structural public-surface exceptions by COM error-mapping folding, chrono
  math consolidation and JSON named-namespace promotion, zero-row surface,
  lowered ceilings/facts/specs/docs/tests and final verification (5
  requirements, 20 scenarios).

### Modified Capabilities

- `quality/public-surface`: the reviewed installed surface target is at most
  494 public headers (at least 83 removals/consolidations), with zero exception
  rows and shrink-only ceilings lowered to measurement.
- `app/compile-surface`: the built-in policy/library-unit scenario records the
  public-header ceiling as 494 instead of 497.
- `core/serialization`: the shared field-extraction vocabulary is defined in
  `nexigen::core::json_field` instead of `nexigen::core::detail`.
- `quality/json-schema-runtime`, `quality/json-schema-production-validation`,
  `quality/json-schema-compiled-data` and `quality/json-schema-conformance`:
  the shared validation runtime/descriptor aliases live in
  `nexigen::core::json_schema` instead of `nexigen::core::detail::json_schema`.

## Impact

- **Performance/latency/memory:** no runtime behavior, allocation, lock,
  `std::memory_order`, latency or memory-layout change. The overloaded COM
  mapper remains compiled out-of-line; 128-bit arithmetic and map functions
  remain inline
  at the same call sites; JSON field/schema helpers stay cold-path and inline
  declarations only; `ValidationFailure` layout (`char path[256]`, `char
  keyword[64]`) and diagnostics stay byte-equivalent. `source_cpp` stays 283.
- **Public API/contracts:** source-level include/namespace migration only:
  three installed public headers are retired/merged (`com/error_mapping.hpp`,
  `core/int128.hpp`, `chrono/domain_map.hpp`), and JSON helper/schema namespace
  `nexigen::core::detail` becomes named `nexigen::core::json_field` /
  `nexigen::core::json_schema`. No public function signatures of module APIs,
  schemas, examples, config API, platform contracts, events or runtime formats
  change; no compatibility shims are added (none of these paths are tagged
  releases). `public-surface.tsv` 3 → 0 rows; `com-groups.tsv` 65 → 64;
  `com/error.hpp` remains vocabulary with forward declarations only.
- **Budgets/facts:** `public_headers` 494; `header_ratio`
  `0.946360153256705` (494/522); headers 548 (494 public + 54 detail);
  `header_closure_over_50` 2; JSON reach 1.4 % (7/494), direct 6; JSON-free
  219; closure-budget rows 40; header-size rows 0; definitions-support 12
  (4 `both`, 8 `com_only`). Modules 19, `source_cpp` 283, CLI 23 unchanged.
- **Code/docs/tests:** delete/move declarations in `include/nexigen/{com,core,
  chrono}`, update consumers/tests/tools/examples and CMake ownership lists;
  update generator constants and regenerate ten owner `generated/
  json_schema_validation.{hpp,cpp}` pairs + production manifest; update
  `cmake/`, `quality/` registries, specs/docs/glossaries/CHANGELOG, active
  quality tests, new capability test/CTest and ADR 0131. Closure >50 headers
  remain 2 and are not touched by this change.
- **Verification:** strict OpenSpec validation, architecture docs/facts/quality
  summary, public-surface/definitions/com-dependencies/install/packaging/
  header-closure/header-size/json-free/json-schema/build-budget/layering/
  detail-privacy/config-api gates; targeted com/chrono/core/json-schema/packaging
  suites; sequential CI tier, both coverage tiers and final eight-cell matrix;
  single-pass ledger closeout with no archive amendments.
