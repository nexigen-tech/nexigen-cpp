# ADR 0131: Close public-surface exceptions

- **Status:** Accepted
- **Date:** 2026-12-28
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0023, ADR 0049, ADR 0077, ADR 0082, ADR 0086, ADR 0098,
  ADR 0122, ADR 0123, ADR 0126, ADR 0130

## Context

`cmake/public-surface.tsv` still carried the three structural detail-namespace
exceptions left by ADR 0130 while `quality/build-budget.tsv` held the
497-header and 0.9521072796934866 ratio ceilings:

- `com/error_mapping.hpp` (240 lines) declared 27 `com::detail::map_error`
  overloads over `<iox2/iceoryx2.hpp>` and was included by public COM adapters;
  all definitions already lived in `src/com/pubsub/error_mapping.cpp`.
- `core/int128.hpp` (186 lines) carried portable 64×64→128 and 128/64 helpers in
  `nexigen::core::detail`, and `chrono/domain_map.hpp` (95 lines) carried the
  Q32 anchored maps consumed by `DomainCoefficient`.
- `core/json_field.hpp` (694 lines) mixed field-extraction helpers and the
  nested `json_schema` validation runtime under `nexigen::core::detail`.

These are real coupling points, so the change retires them by their actual
architectural seams without weakening any gate.

## Decision

### Fold COM error mapping into the vocabulary header

Delete `include/nexigen/com/error_mapping.hpp`. Add forward declarations for
all 27 pinned `iox2` scoped error enums (`iox2::...` and
`iox2::bb::SemanticStringError`, each fixed `std::uint8_t`) and the 27
`[[nodiscard]] Error map_error(...) noexcept` declarations in
`namespace nexigen::com::detail` to existing `include/nexigen/com/pubsub/error.hpp`.
Definitions remain compiled out-of-line in `src/com/pubsub/error_mapping.cpp`,
which now includes `error.hpp`. The vocabulary header adds no `<iox2/iceoryx2.hpp>`
or `<nlohmann/json.hpp>` include; adapters already include `error.hpp`.
`src/com/CMakeLists.txt` drops the old header, `cmake/com-groups.tsv` drops its
transport row (65 → 64: 33 vocabulary, 31 transport) and
`cmake/public-surface.tsv` drops its row. No source unit, target or link edge
is added (`source_cpp` stays 283).

### Consolidate chrono math into `DomainCoefficient`

Delete `include/nexigen/core/int128.hpp` and
`include/nexigen/chrono/domain_map.hpp`. Move the portable `uint128`/`int128`
types and six helpers (`make_u128`, `multiply_u64`, `shift_right_u128`,
`divide_u128_u64`, `mul_shift_i64`, `mul_shift_i64_signed`) into
`namespace nexigen::chrono::detail` in existing
`include/nexigen/chrono/domain_coefficient.hpp`, preserving the
`__SIZEOF_INT128__` fast path, fallback loops and clamping exactly. Move
`domain_scale_shift`, `map_forward`, `map_reverse`, `reciprocal_scale_q32` and
`scale_moved_ppm` into `namespace nexigen::chrono` in the same header before
`DomainCoefficient`; the header stays at 408 lines and keeps inline hot-path
arithmetic with no allocation or lock. Chrono core/device/host-domain/estimator
sources, `time_base_estimator.hpp`, `src/recorder/time_base_resolver.cpp` and
chrono tests include `domain_coefficient.hpp` and use
`nexigen::chrono::detail::*`. Both headers leave their public `FILE_SET`
lists and `cmake/public-surface.tsv` loses the `core/int128.hpp` row.

### Promote JSON helpers and schema runtime to named core namespaces

Keep `include/nexigen/core/json_field.hpp` installed at the same path and
remove `namespace nexigen::core::detail` entirely: field readers live in
`namespace nexigen::core::json_field`; descriptor constants/types,
`ValidationFailure`, `validate_descriptor` and `normalize_lowercase_path` live
in `namespace nexigen::core::json_schema`. `src/core/json_field.cpp` defines
the runtime in `namespace nexigen::core::json_schema`; no function bodies move.
This follows rules 3.4/3.5 (shared utilities use named namespaces; `core/detail`
may not grow) and drops the `core/json_field.hpp` row from
`cmake/public-surface.tsv`.

All in-repo call sites, tests, tools, examples and benchmarks migrate from
`core::detail::read_*`/`to_*`/`collect_*` to `core::json_field::*` and from
`::nexigen::core::detail::json_schema::*` to `::nexigen::core::json_schema::*`.
`cmake/json_contract_model.py` and `cmake/json_contract_render.py` emit the
named alias; `generate_json_schema_contracts.py --write` regenerates all ten
owner `generated/json_schema_validation.{hpp,cpp}` pairs and manifest v3
deterministically (headers 390 / units 5 426 lines within 800/8 000 ceilings,
engine copies 0, 28 schemas / 24 validators / 26 profiles / 1 normalizer / 9
owners). `ValidationFailure` layout (`char path[256]`, `char keyword[64]`),
first-failure order, allow-empty/lowercase/diagnostics and `JSON_NOEXCEPTION=1`
behavior remain byte-equivalent; `check_json_field_vocabulary.py` keeps
`json_field.hpp` as the single definition site.

### Zero-row surface, exact ceilings and records

`cmake/public-surface.tsv` keeps only its `# header\tmodule\treason\tdeadline`
header (0 data rows). `quality/build-budget.tsv` lowers `public_headers` to
494 and `header_ratio` to `494/522 = 0.946360153256705` (reported 0.946),
both citing this ADR; JSON reach stays 1.4 % (7/494), direct carriers 6,
`header_closure_over_50` 2, JSON-free 219, definitions-support 12 (4 `both`,
8 `com_only`), closure budgets 40 and header-size rows 0. Facts become 548
headers (494 public + 54 detail), 19 modules, `source_cpp` 283 and CLI 23.
Active `quality/public-surface`, `app/compile-surface`, `core/serialization`
and JSON-schema specs, `openspec/config.yaml`, docs, glossaries, CHANGELOG and
active tests track 494/548/54/0-row/0.946/64 and the named JSON namespaces;
historical ADRs and archives stay frozen.

Add capability `quality/public-surface-exception-closure` (5 requirements / 20
scenarios, standard/100.0), `tests/quality/public_surface_exception_closure_test.py`
(<= 500 lines) plus its CTest in both Python branches, traceability/risk rows,
generated facts/quality summary and this ADR with the index row.

## Rejected alternatives

- **Move `core/json_field.hpp` into `core/detail/`:** forbidden by rule 3.5
  (`core/detail` may not grow) and cross-module detail privacy; promoting named
  namespaces in the existing header is the smallest surface move.
- **Add a new JSON wrapper header:** violates net-zero-or-smaller surface and
  duplicates the single definition site.
- **Move `error_mapping` declarations into transport headers:** keeps the row or
  bloats every adapter; folding declarations into the existing vocabulary
  header preserves its lightweight include profile and out-of-line definitions.
- **Move `core/int128.hpp` to `chrono/detail/`:** public headers may not include
  their own module detail and `core/detail` may not grow; consolidating into
  `DomainCoefficient` keeps the math inline with no new header.
- **Lower `header_closure_over_50` below 2 here:** the two closure >50 headers
  (`app/application_events.hpp`, `logging/iceoryx2_logger.hpp`) stay above 50;
  their closure wave remains an explicit follow-up.

## Verification

- `check_public_surface.py` reports `ok (494 public header(s), 0 listed)`;
  `check_build_budget.py` reports 494 public headers, ratio 0.946 (494/522),
  JSON 1.4 % (7/494), direct 6 and closure >50 = 2;
  `check_com_dependencies.py` reports 64 headers (33/31); `check_json_free.py`
  219; `check_definitions_support.py` 12 (4/8); `check_header_closure.py` 40;
  `check_header_size.py` 0.
- Targeted com/chrono/core/json-schema/packaging suites, the new capability
  test, strict OpenSpec validation, `scripts/run-quality-gates.sh`,
  `scripts/validate.sh --tier ci --j 64`, both coverage tiers
  (`--tier coverage`, `--tier coverage-com`) and the sequential eight-cell
  Debug/Release/TSan/ASan × COM/COM-free `scripts/run-test-matrix.sh -j 64`
  matrix pass with zero failures and only existing named skips.
- Post-archive facts are 19 modules, 548 headers (494 public + 54 detail), 283
  `source_cpp`, 23 CLI, 249 capabilities, 1 937 requirements, 5 938 scenarios,
  130 ADRs and 422 archived changes; one-pass ledger closeout runs
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor close-public-surface-exceptions --date 2026-12-28` with no
  duplicate `(archive, successor, date)` rows and unchanged predecessor archive
  bytes.

## Migration

No runtime behavior, schema, example, config API, platform contract or
hot-path change is required. Source-level migrations: COM adapters include
`<nexigen/com/pubsub/error.hpp>` instead of the removed
`<nexigen/com/error_mapping.hpp>`; chrono consumers include
`<nexigen/chrono/domain_coefficient.hpp>` and use `nexigen::chrono::detail`;
JSON field readers use `nexigen::core::json_field` and schema runtime users use
`nexigen::core::json_schema`. Rollback is a revert of this change and its
registry/spec/docs updates.
