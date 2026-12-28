# ADR 0126: Compiled generated schema data

- **Status:** Accepted
- **Date:** 2026-12-28
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0109, ADR 0110, ADR 0111, ADR 0122, ADR 0123, rule 8.7

## Context

ADR 0123 moved the JSON-schema validation engine into one compiled private
runtime (`nexigen::core::detail::json_schema` declared in existing
`include/nexigen/core/json_field.hpp` and defined in `src/core/json_field.cpp`),
but the generated production descriptor tables and thin wrapper definitions
remained `constexpr`/inline data in ten owner headers. Those ten headers held
5 446 lines (4 908 descriptor-table lines, 378 wrapper/footer lines and 160
preamble lines) and were parsed by 26 production parser translation units,
even though every owner target already links `nexigen_core`.

The single generated-header ceiling of 6 000 lines was 90.8 % consumed. The
tables and wrappers are cold-path data, not hot-path code, so keeping them
header-resident mixed expensive header parse surface with compiled data and
left almost no room for the next schema wave.

## Decision

Pair every generated production owner header with one private compiled owner
unit:

- `generated/json_schema_validation.hpp` is declaration-only: generated banner,
  `#pragma once`, `// clang-format off`, `<nlohmann/json.hpp>` and
  `<nexigen/core/json_field.hpp>`, the owner
  `nexigen::<owner>::generated_json_schema` namespace, the
  `ValidationFailure` alias to the shared runtime type, per-schema
  `// ---- schema: id@version ----` markers and `noexcept` declarations of every
  `validate_<schema>`, `validate_<schema>_<profile>` and
  `normalize_<schema>_<profile>` symbol. It contains no `namespace detail`
  tables, `constexpr`, table data, function bodies or engine tokens.
- `generated/json_schema_validation.cpp` includes `"json_schema_validation.hpp"`,
  owns the `constexpr` descriptor tables in its owner `detail` namespace
  (preserving `// fields:`, `// property:`, `// node:` and `// profile:` markers
  and deterministic ordering) and defines every validator/normalizer out of
  line, delegating to `detail::validate_descriptor(...)` or
  `detail::normalize_lowercase_path(...)`. Definitions are no longer `inline`.
- All ten owners are covered, including the recorder mirror
  (`src/recorder/generated/json_schema_validation.{hpp,cpp}` in namespace
  `nexigen::recorder`), while `production_owner("recorder-config")` remains
  `exec` for manifest/catalog ownership.
- The shared engine in `include/nexigen/core/json_field.hpp` /
  `src/core/json_field.cpp` and the test-support descriptor header/manifest are
  unchanged.

### Measured generated volumes

| Owner | Header lines | Unit lines |
|---|---:|---:|
| app | 33 | 214 |
| chrono | 42 | 542 |
| com | 24 | 134 |
| exec | 53 | 1304 |
| logging | 60 | 1109 |
| metrics | 51 | 487 |
| recorder | 28 | 421 |
| tracing | 51 | 495 |
| observe | 24 | 332 |
| probe | 24 | 388 |
| **Total** | **390** | **5426** |

The generated headers total 390 lines (down from 5 446; the old 6 000-line
combined ceiling is replaced by a **800-line** declaration-header ceiling,
`MAX_PRODUCTION_HEADER_LINES = 800`) and the compiled units total 5 426 lines
(5426; bounded by a separate **8 000-line** unit ceiling,
`MAX_PRODUCTION_UNIT_LINES = 8000`). Combined output is 5 816 lines. Expected
headroom is roughly 2x on headers and about 2 600 lines on compiled units for
future schemas.

### Generator, manifest and gates

`cmake/generate_json_schema_contracts.py` adds `production_unit_path(owner)`
and `production_output_map(compiled)` (both `.hpp`/`.cpp` paths to owner and
schemas, including the recorder mirror). `render_production_header` emits the
declaration-only header; `render_production_unit` emits the compiled unit.
Input validation still completes before any write, so invalid schemas,
unsupported keywords, non-local refs or malformed profiles leave every output
byte-identical.

The production manifest becomes `# production_descriptors 3` with 12 columns:
`# owner<TAB>schema<TAB>version<TAB>profile<TAB>header<TAB>source<TAB>validator_symbol<TAB>normalizer_symbol<TAB>nodes<TAB>fields<TAB>required<TAB>sha256`.
`source` is the owner `.cpp` path; 26 profile rows, digest semantics and values
are unchanged (`PRODUCTION_MANIFEST_FIELDS=12`).

`check_json_contract_generated.py --report` reports per-owner header and source
paths plus:

```text
production_runtime=nexigen/core/json_field.hpp; production_engine_copies=0; production_header_lines=390; production_unit_lines=5426; production_lines=5816
```

Both outputs are byte-checked, guarded against table/body tokens in headers and
engine tokens in either file, and fail closed when the header total exceeds
800 or the unit total exceeds 8 000 (naming surface, owner, measured count and
ceiling). Missing either paired file reports schema, owner and path.
`check_json_schema_enforcement.py` understands manifest v3 and verifies that
declared symbols exist in headers and definitions exist in units.

### CMake, configure, conformance and coverage ownership

Generated `.cpp` files are added to existing owner targets only:
`nexigen_app`, `nexigen_chrono`, `nexigen_exec_manifest`, `nexigen_logging`,
`nexigen_metrics`, `nexigen_recorder`, `nexigen_tracing`,
`nexigen_observe_model` and `nexigen_probe_core`; `nexigen_com` picks its unit
up through its existing `GLOB_RECURSE`. No generated `.hpp` is a CMake source,
and there is no new target, module, CLI tool, link edge or install artifact.
All owner targets already link `nexigen_core`.

Both conformance targets resolve all ten owner validators in COM-free and
tools-off configurations without adding tool targets: the main conformance
target compiles the com generated unit directly in COM-free builds, always
compiles the observe generated unit, and compiles the probe generated unit when
`NEXIGEN_BUILD_PROBE=OFF` (linking `nexigen_probe_core` when ON). The observe
conformance target gets its observe unit from `nexigen_observe_model` and
compiles the probe unit when probe is OFF (linking `nexigen_probe_core` when
ON). Configure-baseline fixtures record the new source rows; probe stays absent
while opt-in is OFF. `cmake/coverage-exclusions.tsv` replaces the generated
`.hpp` globs with `src/*/generated/json_schema_validation.cpp` and
`tools/*/src/generated/json_schema_validation.cpp`, citing ADR 0110/0126.

### Surface and build budget

`source_cpp` rises by the eight new `src/` units from 275 to 283; the two
tool-local units raise the total `.cpp` denominator from 512 to 522.
`quality/build-budget.tsv` lowers `header_ratio` value and target from
0.9765625 to `0.9578544061302682` (500/522; reported as 0.958) and cites this
ADR. Public headers stay 500 (553 total, 53 detail), modules 19, CLI 23,
`public-surface.tsv` six rows, 14 platform contracts, 28 schemas, JSON reach
1.4 % (7/500), direct carriers 6, JSON-free 219 and closure >50 = 2.

### Compile-time and object-size observation

A non-gating manual observation on 2026-12-28 used GCC 15.2.0
(`/usr/bin/c++`) with the flags from the Debug `build-verify` compile database
(PCH include omitted so generated-header parsing is visible) on the
representative `src/exec/suite/suite_manifest.cpp` translation unit:

| Measurement | Before (HEAD, inline header) | After (declaration header + unit) |
|---|---:|---:|
| Generated header lines | 1 306 | 53 |
| Parser TU median compile time (5 runs) | 3 725.8 ms | 3 820.1 ms |
| Parser TU object size (`-g`, bytes) | 8 358 424 | 8 304 952 |
| Parser TU text+data (`size`, bytes) | 640 673 | 619 669 |
| Compiled exec owner unit object (`-g`, bytes) | — | 627 912 |
| Compiled exec owner unit text+data (bytes) | — | 45 036 |

The parser TU median compile time was unchanged within run-to-run variance
because `nlohmann/json.hpp` and the shared includes dominate this TU; the
owner header/unit split reduces the generated header from 1 306 to 53 lines
and shrinks each parser object by 53 472 bytes (21 004 text+data bytes), while
the three exec schema tables and wrapper definitions are compiled once into
the generated unit (median unit compile time 1 184.8 ms across 3 runs). This
is an observation, not a gate; measurement method and host load can change the
timing figures.

## Rejected alternatives

- **Keep inline tables in headers (status quo):** retains 5 446 header lines
  parsed by 26 TUs and leaves only 554 lines of headroom under the 6 000-line
  ceiling.
- **Move only tables out of line and keep wrappers inline:** wrappers would
  still emit inline definitions in every parser TU and the header surface would
  remain definition-bearing.
- **Emit one compiled unit per schema instead of per owner:** ten owner units
  match existing target ownership and link closure; per-schema units would
  multiply CMake source lists and duplicate owner-level shared metadata tables.
- **Use a new public or shared generated header:** generated production
  outputs stay private owner-local and never installed; a new public header
  would violate the net-zero-or-smaller public-surface rule (ADR 0122).
- **Replace the single 6 000-line ceiling with one 6 000-line header+unit
  total:** that keeps the imminent schema-growth blocker and mixes cheap header
  parse surface with compiled data. The paired 800/8 000 ceilings instead
  tighten the header surface while explicitly bounding compiled data.

## Migration

No API, schema, profile, config, platform-contract, diagnostics or runtime
migration is required. Regeneration via
`python3 cmake/generate_json_schema_contracts.py --root . --write` rewrites the
paired files deterministically; rollback is a revert of the change commit(s),
with regeneration restoring the prior inline headers and manifest v2.

## Verification

- `check_json_contract_generated.py --root . --report` reports 24 validators,
  26 profiles, 1 normalizer, 9 owners, `production_engine_copies=0`,
  `production_header_lines=390`, `production_unit_lines=5426`,
  `production_lines=5816`; the manifest is 26 rows x 12 columns.
- `check_json_schema_compatibility.py --report` keeps 28 schemas (24 config),
  62 valid / 114 invalid examples, migration 0; field coverage keeps 1 141
  paths / 2 365 rows / 76 probes; node/field/required counts stay
  1 073/803/299 and profile `sha256` values are byte-equal to baseline.
- Generated `json_schema_validation.cpp` units build in existing targets;
  COM-free/tools-off and probe-enabled configurations link without duplicate
  definitions; configure baselines, packaging/install, layering and header
  budgets pass.
- Targeted generator/enforcement/runtime/compiled-data tests, static gates,
  CI tier, both coverage tiers and the canonical sequential eight-cell
  `scripts/run-test-matrix.sh -j 64` pass with no floor or unrelated ceiling
  lowered.
