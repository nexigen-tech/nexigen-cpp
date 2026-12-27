# Design

## Context

See `proposal.md` — Why. State on clean `HEAD 54dc53a8`:

- **19 modules, 553 headers (500 public + 53 `detail/`), 274 `source_cpp`,
  23 CLI tools**, 240 capabilities, 1 891 requirements, 5 756 scenarios,
  121 ADRs, 413 archived changes; 13 platform contracts; 28 JSON schemas
  (24 config), 62 valid / 114 invalid examples, `migration_candidates=0`;
  24 production validators, 26 profiles, 1 normalizer, 9 owners; node/field
  counts 1 073 / 803 / 299; field coverage 1 141 paths / 2 365 rows / 76
  probes;
- **10 owner-generated production headers** total **11 136 lines**:
  `src/exec` 1 875, `src/logging` 1 680, `src/chrono` 1 113, `src/tracing`
  1 066, `src/metrics` 1 058, `src/recorder` 992,
  `tools/nexigen-probe` 959, `tools/nexigen-observe` 903, `src/app` 785,
  `src/com` 705. Each starts with the identical **596-line inline engine**
  (descriptor structs, `ValidationFailure`, `PathBuffer`, flags/type bits,
  `validate_node`/`validate_descriptor`, lowercase normalization) = **5 960
  duplicated lines**; only **5 176 lines** are schema/profile tables and
  wrappers;
- `include/nexigen/core/json_field.hpp` is 543 lines, already an accepted
  `public-surface.tsv` row (shared cold-path JSON field vocabulary, listed
  detail-namespace helper, deadline 2027-03-31) and one of the six public
  direct JSON carriers; `include/nexigen/core/settings_io.hpp` is 705 lines;
  `src/core/` has `error_code_json.cpp`, `log_level_json.cpp`,
  `vocabulary_json.cpp`; `nexigen_core` is STATIC and every owner target
  (`app`, `chrono`, `com`, `exec`, `logging`, `metrics`, `recorder`, `tracing`,
  `tools/nexigen-observe`, `tools/nexigen-probe`) already links it;
- `quality/json-schema-profiles.tsv` has `# schema_profiles 1` and 26 rows
  (24 config schemas each with `partial`, plus `suite-manifest/full` with
  lowercase paths and `recorder-config/manifest` with allow-empty path);
  `parse_profiles` rejects any version other than 1 and neither the platform
  contract registry nor baseline compatibility checks profile changes;
- `quality/build-budget.tsv`: `header_ratio` 0.984251968503937 (500/508);
  public headers 500, JSON reach 1.4 % (7/500), direct carriers 6, closure
  >50 = 2; `public-surface.tsv` six rows; `header-size-budget` `# ceiling 0`;
- generated headers are tracked under `src/<owner>/generated/` and
  `tools/<tool>/src/generated/`, private owner-local (not installed, not in
  CMake targets/lists, included only by owner parser `.cpp` and conformance
  tests); generator `cmake/generate_json_schema_contracts.py` renders the
  engine inline from Python string literals (`render_production_header`).

## Goals / Non-Goals

**Goals:**

- One hand-written private C++ validation runtime in `nexigen_core`:
  declarations in existing `include/nexigen/core/json_field.hpp`, definitions
  once in new `src/core/json_field.cpp`; no new public header/module/target.
- Generated owner headers shrink to tables + aliases + `validate_*`/
  `normalize_*` wrappers, retaining owner namespace symbols and exact
  behavior; combined lines 11 136 → ≤ 6 000 (expected ~5 500); engine copies 0.
- Register `quality/json-schema-profiles.tsv` as versioned platform contract
  `json-schema-profiles` with source-marker/version sync, baseline-aware
  semantic-change ratchet and ADR-backed version bump; contracts 13→14.
- Preserve every schema dialect, example, validator/profile/normalizer
  result, `ValidationFailure` layout, diagnostics, public surface 500/553/53,
  JSON metrics (1.4 %/6/219/2) and runtime hot paths; `source_cpp` 275,
  `header_ratio` lowered to 500/509, configure fixtures updated.
- New capability `quality/json-schema-runtime` (5 req/20 scenarios), ADR 0123,
  docs/rules/facts/tests and final full-matrix verification.

**Non-Goals:**

- No schema file, catalog row/version, example, profile-row semantic, normalizer
  path, parser acceptance/rejection, error code, diagnostic, redaction/default
  or JSON dialect change; no new schema/profile.
- No new public header (public headers stay 500/553/53; the net-zero rule and
  6 `public-surface.tsv` rows hold); no new CMake target, module edge, CLI or
  feature; no Python/CMake build-time runtime dependency in production; no new
  file/IO/JSON-schema-object runtime behavior.
- No removal of Python/C++ parity fixtures, field-coverage probes, contract
  gates or conformance tests; no lowering of coverage/ratchet floors.

## Decisions

### D1. Runtime location, ownership and declarations

The shared runtime is **hand-written, non-generated, private implementation**
that must be visible to owner private headers and tools without adding a
public header or cross-module private include. Existing
`include/nexigen/core/json_field.hpp` is the only suitable public-path core
header: it already owns shared cold-path JSON helpers, is a single existing
direct parser carrier (no new JSON reach), is already listed as an accepted
`public-surface.tsv` row, has 457 lines of headroom under the 0-line
header-size ceiling, and is included by logging's private detail JSON helper.

- In `include/nexigen/core/json_field.hpp`, inside existing
  `namespace nexigen::core::detail`, add
  `namespace nexigen::core::detail::json_schema` containing:
  - `inline constexpr` constants: `kNoIndex`, `kFlagHasConst`..`kFlagHasItems`
    (11 flags), `kTypeObject`..`kTypeNull` (7 bits), `kMaxRefDepth = 512U`;
  - `enum class LiteralKind : std::uint32_t { null_value=0, boolean=1,
    integer=2, number=3, string=4 };`
  - `LiteralDescriptor`, `PropertyDescriptor`, `NodeDescriptor`,
    `SchemaDescriptor` copied verbatim (same field order/types/defaults);
  - `ValidationFailure { char path[256]{}; char keyword[64]{}; };`
  - `[[nodiscard]] bool validate_descriptor(const SchemaDescriptor&,
    const nlohmann::json&, ValidationFailure&, bool relax_required) noexcept;`
  - `void normalize_lowercase_path(nlohmann::json&, std::string_view) noexcept;`
  (plus include `<string_view>`; Doxygen comments mandatory).
- Add **`src/core/json_field.cpp`** containing the engine definitions moved
  verbatim from the generated template (`PathBuffer`, `fail`, `node_at`,
  `string_at`, `literal_equals`, `instance_type_bits`, `type_matches`,
  `has_property`, `check_type_and_literals`, `check_number`, `check_string`,
  `check_array`, `check_properties`, `check_additional`, `check_object`,
  `check_branches`, `validate_node`, `validate_descriptor`,
  `lowercase_node_text`, `path_segment_key`, `normalize_array_children`,
  `normalize_lowercase_path`) with the same `noexcept`, includes (`<cmath>`,
  `<regex>`, `<string>`, etc.) and first-failure order. `nexigen_core` uses
  `file(GLOB ... *.cpp)`, so it compiles automatically; all owners already
  link `nexigen_core` (verify link graph and CMake lists during
  implementation; no new links needed).
- Public surface: `public_headers` stays 500 (553 total, 53 detail);
  `cmake/public-surface.tsv` keeps 6 rows and updates only the
  `nexigen/core/json_field.hpp` reason to mention shared JSON-schema runtime
  (deadline 2027-03-31 unchanged); header stays below 1 000 lines; no new
  namespace/API in public namespace (only `core::detail::json_schema`).
  `source_cpp` 274→275; `header_ratio` denominator 508→509, exact value
  `500/509 = 0.9823182711198428`; lower `quality/build-budget.tsv` value and
  target in the same change and set row ADR to
  `0123-shared-json-schema-runtime.md` (ADR text names `header_ratio` and
  value). JSON reach/direct carriers/JSON-free/closure ceilings unchanged.
- Configure/ownership: update `tests/quality/fixtures/configure-baseline-com.tsv`
  and `configure-baseline-nocom.tsv` `nexigen_core SOURCES` to
  `${SOURCE}/src/core/error_code_json.cpp,${SOURCE}/src/core/json_field.cpp,${SOURCE}/src/core/log_level_json.cpp,${SOURCE}/src/core/vocabulary_json.cpp`
  (or regenerate via configure baseline); no FILE_SET/install change.

### D2. Generated owner headers become tables + aliases + wrappers

`cmake/generate_json_schema_contracts.py::render_production_header` stops
emitting engine source. Generated header shape:

```cpp
// GENERATED FILE - DO NOT EDIT.
// Generated by cmake/generate_json_schema_contracts.py from quality/json-schemas.tsv.
// Private owner-local production validators; deterministic output (no host paths).
#pragma once
// clang-format off
#include <cstdint>
#include <string_view>
#include <nlohmann/json.hpp>
#include <nexigen/core/json_field.hpp>

namespace nexigen::<owner>::generated_json_schema {
using ValidationFailure = ::nexigen::core::detail::json_schema::ValidationFailure;
namespace detail {
using ::nexigen::core::detail::json_schema::LiteralDescriptor;
using ::nexigen::core::detail::json_schema::LiteralKind;
using ::nexigen::core::detail::json_schema::NodeDescriptor;
using ::nexigen::core::detail::json_schema::PropertyDescriptor;
using ::nexigen::core::detail::json_schema::SchemaDescriptor;
using ::nexigen::core::detail::json_schema::kNoIndex;
// schema/profile constexpr tables (kStrings_*, kLiterals_*, kEnumLiterals_*,
// kProperties_*, kRequired_*, kNodeLists_*, kNodes_*, kSchema_*)
}
// thin wrappers:
[[nodiscard]] inline bool validate_<schema>(const nlohmann::json& value,
                                            ValidationFailure& failure) noexcept {
    return ::nexigen::core::detail::json_schema::validate_descriptor(
        detail::kSchema_<ident>, value, failure, false);
}
// validate_<schema>_<profile>(...) with relax/allow-empty table/view
// normalize_<schema>_<profile>(nlohmann::json& value) noexcept loops
// ::nexigen::core::detail::json_schema::normalize_lowercase_path(value, path)
} // namespace nexigen::<owner>::generated_json_schema
```

- Keep every generated marker/comment used by drift diagnostics (`// ---- schema: id@version ----`, `// fields:`, `// property:`, `// node:`, `// profile:`) and deterministic ordering; tables retain owner `detail` namespace names (`kSchema_*`, `kNodes_*`, etc.) so `_header_sections`/`_first_differing_field` work unchanged.
- Owner public wrapper names/namespaces/signatures, `ValidationFailure` fields
  (`char path[256]`, `char keyword[64]`), table values and generated manifest
  columns (`# production_descriptors 2`: owner/schema/version/profile/header/
  validator_symbol/normalizer_symbol/nodes/fields/required/sha256) stay;
  SHA-256 values change because header bytes changed; regenerate all outputs
  with `--write`. No schema/version/profile-row change.
- Line budget: 596-line engine prefix per file becomes ~30–40 lines of
  includes/aliases; 11 136 total → expected ~5 500; enforce
  `MAX_PRODUCTION_GENERATED_LINES = 6000` in the generated-output guard/report
  and record measured per-owner totals in ADR 0123. Per-owner output remains
  private owner-local under the same paths, not in CMake lists/install,
  included only by owner parser `.cpp` and conformance tests.
- Generator tests/fixtures: `json_contract_generated_gate_test.py` fixture
  checks include `<nexigen/core/json_field.hpp>`, `using ValidationFailure`
  alias, wrappers/tables, no engine tokens, no `nexigen/tools/contracts`;
  fixture root may write a dummy `include/nexigen/core/json_field.hpp` for
  guard/content checks (generator does not compile). Repository checks update
  `char path[256]` assertion to shared include/alias/forbidden-engine checks
  and facts `source_cpp: 275`.

### D3. Versioned profile registry platform contract and baseline ratchet

- Add registry row to `quality/platform-contracts.tsv`:
  `json-schema-profiles\ttools/nexigen-observe\tjson-schema-profiles\t1\tquality/json-schema-profiles.tsv\tschema_profiles 1\t0123-shared-json-schema-runtime.md`.
  Add `json-schema-profiles` to `ALLOWED_KINDS` in
  `cmake/check_contract_compatibility.py` and to
  `docs/agents/platform-contracts.md` kinds/sync docs. Existing 13 rows
  unchanged; contracts report 14; ADR 0123 mentions `platform-contracts` and
  `json-schema-profiles`; source marker literal `schema_profiles 1` already
  exists in `quality/json-schema-profiles.tsv`.
- `cmake/json_schema_engine.py::parse_profiles` accepts any positive
  `# schema_profiles N` (regex already captures N), returns that version, and
  error text names `# schema_profiles N`; keep strict column/profile/token/path
  validation and mandatory `partial` row for every config schema;
  `load_profiles`/generator propagate version. `quality/json-schema-profiles.tsv`
  stays `# schema_profiles 1` (no semantic change).
- `cmake/check_json_schema_enforcement.py` additions:
  1. **Contract sync:** parse `quality/platform-contracts.tsv` (strict enough
     to fail malformed/duplicate/whitespace), require exactly one
     `json-schema-profiles` row with kind `json-schema-profiles`, source
     `quality/json-schema-profiles.tsv`, version == profiles version, marker
     `schema_profiles <version>`, accepted ADR mentioning `platform-contracts`
     and `json-schema-profiles`; missing/mismatch/duplicate/stale marker fails
     naming row/file/values. (Existing contract gate still enforces marker/
     baseline/ADR for the registry row itself.)
  2. **Baseline compatibility:** add `--baseline PATH` and `--git-ref REF`
     (default `HEAD`, same semantics as compatibility gate: absent git
     baseline skips comparison; explicit unreadable/malformed baseline exits 2).
     Compare canonical semantic row map `(schema, profile) ->
     (required, allow_empty, lowercase)` and version. Any added/removed/changed
     row requires current version > baseline version (semantic-change bump);
     version decrease fails; version bump without semantic change is allowed;
     malformed baseline fails; fixture tests cover no-bump failure, bump+new
     contract ADR success, version decrease, row removal, marker drift.
  3. Report version + contract sync in `--report`; keep existing profile/
     parser/coverage/normalizer checks.

### D4. Preserving behavior, diagnostics, safety and performance

- Engine code moves verbatim (same `noexcept`, `std::regex` usage cold path,
  bounded buffers, `kMaxRefDepth = 512U`, same traversal/first-failure order,
  same `nlohmann::json` accessors under `JSON_NOEXCEPTION=1`, no throwing,
  no file/Python/schema runtime). No allocation added on hot paths; JSON
  validation remains cold-path; no header prints.
- `ValidationFailure` layout and owner generated symbols are unchanged
  (`ValidationFailure` alias has same type/fields/size; wrapper signatures
  identical); Python oracle/parity fixtures (`tests/contracts/fixtures/parity`),
  62/114 golden examples, `parser-partial` probes, field coverage count
  (1 141 paths/2 365 rows/76 probes) and production parser tests stay; add
  focused conformance/runtime tests if coverage module `core` (line 97.6 /
  branch 89.3 floors) needs them; never lower floors.
- Link/ownership: no new module edge or target; `nexigen_core` gains one
  object; all owners already link `nexigen_core`; tools observe/probe link it;
  COM-free/tools-off configure baselines updated; install/rpath unaffected;
  `source_cpp` 275, `header_ratio` 0.9823182711198428.
- `quality/build-budget.tsv`: update `header_ratio` value/target to exact
  measured 500/509 and ADR 0123; keep public 500, JSON reach 1.4, direct 6,
  closure 2 rows/ADRs unchanged; docs values (`quality-gates`,
  `docs/architecture`, `README`, project brief/overview/Russian) update
  274→275, 508→509, 0.984→0.982, 13→14 contracts, generated-runtime notes.
  Facts after archive: `source_cpp` 275; other header facts unchanged.

### D5. Guardrails, tests and documents

- **Generator/gate guard:** in `render_outputs`/`check_outputs` or
  `check_json_contract_generated.py`: every owner production header must
  contain `#include <nexigen/core/json_field.hpp>` and
  `ValidationFailure = ...core::detail::json_schema::ValidationFailure`, must
  not contain engine tokens (`validate_node(`, `PathBuffer`, `struct
  ValidationFailure {`, `struct SchemaDescriptor {`, `struct NodeDescriptor {`,
  `inline bool validate_descriptor(`, `kMaxRefDepth`), and total generated
  owner lines ≤6000; failure names owner/schema/header and offending token;
  report adds `production_runtime=nexigen/core/json_field.hpp;
  production_engine_copies=0; production_lines=<N>` (keeping existing
  `production_validators=24; production_profiles=26; production_normalizers=1;
  production_owners=9` output).
- **Scenario tests:** add `tests/quality/json_schema_runtime_test.py`
  (compiler-free fixture/gate tests, registered in CTest like
  `public_surface_compression_test`, both CMake branches with skip-return-77)
  with `@scenario quality/json-schema-runtime#...` tags for all 20 scenarios
  (shared runtime location/include/aliases, compact line ceiling, no engine
  copies, parity behavior, failure layout/cold path, profile contract sync/
  baseline bump/decrease/marker drift/malformed, generation determinism/hand
  edit/COM-free/link graph, docs/facts/final). Extend existing
  `json_schema_enforcement_gate_test.py` (platform row/ADR fixture + baseline
  tests), `json_contract_generated_gate_test.py` (shared include/forbidden
  engine/line guard/facts 275), `json_schema_engine_test.py` (version N
  parse), `platform_contracts_gate_test.py` (new kind row acceptance), and
  conformance tests with shared runtime assertions as needed.
- **Traceability:** add `quality/traceability.tsv` row
  `quality/json-schema-runtime` binding the new Python test, conformance
  tests, config/enforcement/generated gates, and
  `quality/traceability-risk.tsv` row `standard 100.0 ... measured 20/20`.
- **ADR 0123:** `docs/adr/0123-shared-json-schema-runtime.md` (Accepted,
  2026-12-27) records the single core runtime location/ABI-layout, generated
  tables/wrappers-only contract, line reduction 11 136→measured, profile
  contract `json-schema-profiles` version/baseline/ADR semantics, rejected
  alternatives (keep 10 inline engines; add a new public schema header;
  header-only runtime inline; per-module compiled copies; change schema/profile
  semantics; bypass platform contract registry), migration/regeneration steps
  and verification including full matrix; add `docs/adr/README.md`.
- **Docs:** update `docs/agents/json-schema-production-validation.md`,
  `json-schema-enforcement.md`, `json-schema-conformance.md`,
  `json-schemas.md`, `platform-contracts.md`, `architecture-rules.md` rule
  8.7, `AGENTS.md`, `openspec/config.yaml` JSON-schema context if needed,
  `docs/agents/quality-gates.md` (counts/values/commands/ADR list),
  `docs/architecture.md` facts, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` + `.doc`,
  README facts, `CHANGELOG.md`, `GLOSSARY.md`/`GLOSSARY_RUS.md` (new terms
  shared JSON-schema runtime/profile contract), module docs that mention
  generated validators (`logging/metrics/tracing/chrono/com/app/config-api`
  docs) and archived-change amendments after closeout.

## Risks / Trade-offs

- **`core/json_field.hpp` growth / naming:** existing accepted listed row
  grows from 543 to ~750 lines but stays below 1000 (`# ceiling 0`); keep
  declarations grouped/`detail::json_schema` with Doxygen; update row reason;
  do not touch public namespace or add headers. If size approaches 1000,
  trim comments/keep definitions in `.cpp` rather than adding a header.
- **Out-of-line call cold-path only:** shared runtime calls from inline
  wrappers are cold-path config parsing; verify no latency/allocation/hot-path
  regressions and link `nexigen_core` for all owners; no schema parsing at
  runtime/global init.
- **Coverage floor core 97.6/89.3:** engine moves into `src/core/json_field.cpp`
  from generated headers; conformance/parity suites exercise all branches;
  run both coverage tiers and add targeted runtime tests for uncovered
  branches (depth, refs, additionalProperties, branches, normalization) if
  needed; never lower floors.
- **Profile contract baseline compatibility:** enforcement gate adds
  `--baseline`/`--git-ref`; fixture roots without git baseline skip absent
  baseline like other gates; repo CI has git history; update all fixture
  writers to include `quality/platform-contracts.tsv` + accepted ADR so the
  strict contract-sync check passes in tests.
- **Generated guard false positives:** forbid only engine-definition tokens,
  not table/wrapper tokens (`nlohmann::json`, `noexcept`, `ValidationFailure`
  alias, tables comments); fixture tests pin allowed/rejected cases; line
  ceiling 6000 leaves margin above expected ~5 500.
- **Docs/tests hardcoded old values:** finite updates 274→275, 508→509,
  0.984→0.982, 13→14 contracts, generated-header content assertions, configure
  fixtures; gate facts change `source_cpp=275`; grep-check all active docs/tests.

## Verification

- `openspec validate consolidate-json-schema-runtime --strict`,
  `openspec validate --specs --strict`; after archive facts/amendments.
- `python3 cmake/check_json_contract_generated.py --root . --report`
  (deterministic, 24 validators/26 profiles/1 normalizer/9 owners,
  `engine_copies=0`, generated lines ≤6000, refreshed SHA manifest);
  `check_json_schema_enforcement --report` (14 contracts, profile sync,
  baseline bump fixtures); `check_json_schema_compatibility --report`
  (28/24, 62/114, migration 0); `check_json_schema_field_coverage`
  (1 141/2 365/76); `check_contract_compatibility --report` (14);
  `check_build_budget` (500/0.982/1.4 %/6/2), `check_public_surface`
  (500/6), `check_header_size` (0), `check_layering`, `check_json_free` (219),
  `check_configure_baseline`, install/packaging, docs links/spec consistency.
- Targeted/full C++/Python suites: core/config/conformance/parity/observe/
  probe/logging/metrics/tracing/chrono/com/app/exec/recorder schema tests,
  quality gate fixture tests, both coverage tiers, sequential CI tier and
  canonical eight-cell `scripts/run-test-matrix.sh -j 64`; temp-copy negative
  fixtures for engine reintroduction, missing shared include, profile
  no-bump/marker drift/version decrease, contract row removal, stale lists.
