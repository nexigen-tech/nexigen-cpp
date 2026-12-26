# ADR 0114: Unified config API guardrail — multi-module registry and data-driven gate

- **Status:** Accepted
- **Date:** 2026-12-26
- **Change:** `config-api-guardrail`
- **Specs:** `quality/config-api`
- **Decision:** Replace the logging-specific
  `quality/logging-config-api.tsv` (`# logging_config_api 2`) and
  `cmake/check_logging_config_api.py` with the unified multi-module registry
  `quality/config-api.tsv` (`# config_api 1`, columns `module`, `header`,
  `type`, `member`, `role`, `adr`) and deterministic gate
  `cmake/check_config_api.py`. Migrate all 34 logging rows (6 types, 30 raw
  members, 4 validated types, 6 headers) under module `logging` with unchanged
  ADR references (0112/0113). Share one strict parser, comment/string-safe
  member extractor and validated-type/factory guardrail; drive per-module
  policy from the data table `MODULE_RULES` (required nested policy members,
  forbidden flattened duplicate fields, removed config headers and optional
  explicit factory names). Add fixture test
  `tests/quality/config_api_gate_test.py`, CTests
  `nexigen_config_api_gate`/`nexigen_config_api_gate_selftest` in both Python
  branches of `tests/CMakeLists.txt`, the `check_config_api` runner entry,
  new capability `quality/config-api` (4 requirements, 16 scenarios), rule 7.9
  update, `docs/agents/config-api.md` and ADR index/traceability/risk rows.
  Runtime code, public headers, `source_cpp`, CLI tools, JSON schemas and
  platform contracts stay unchanged; no compatibility wrapper keeps the old
  logging-named gate or registry.
- **Gates:** `openspec validate config-api-guardrail --strict`,
  `openspec validate --specs --strict`, `openspec validate --archived --strict`,
  `python3 cmake/check_config_api.py --root . --report`,
  `python3 tests/quality/config_api_gate_test.py`,
  `python3 cmake/check_ratchet.py --root .` and `--self-test`,
  `python3 cmake/gen_scenario_map.py --root . --check` and `--self-test`,
  `python3 cmake/check_traceability.py --root .` and `--self-test`,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 cmake/check_docs_links.py --root .`,
  `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci --j 64` and
  both coverage tiers.

## Context

`logging-config-encapsulation` (ADR 0112) introduced
`quality/logging-config-api.tsv` and `cmake/check_logging_config_api.py`;
`validated-logger-config` (ADR 0113) bumped the registry to v2 with
validated-type rows. The planned metrics, tracing, chrono, COM spool and
app-settings waves need the same construction-config hygiene. The logging
gate's parser, member extractor, validated-type checks, report and exit codes
are already module-neutral; only its registry path, version line, column
leading `module` and policy constants were logging-specific. Copying the
logging registry/gate/CMake/runner/test set per module would create
near-identical registries and gates that could drift.

## Decisions

### D1. Unified registry schema `quality/config-api.tsv`

The first non-empty line is `# config_api 1`, the second is
`# module<TAB>header<TAB>type<TAB>member<TAB>role<TAB>adr`. Each row must name
an existing module directory under `include/nexigen/<module>/`, a header
owned by that module (`<module>/...hpp`), a type declared in that header, a
member identifier or `-` only for role `validated-config`, a role token
matching `^[a-z][a-z0-9_-]*$` and an Accepted ADR under `docs/adr/`
mentioning `config-api`. `(module, type, member)` is unique; a type maps to
one owning module/header. Logging rows remain on ADR 0112/0113 unchanged.

### D2. Shared parser/extractor with data-driven `MODULE_RULES`

`cmake/check_config_api.py --root DIR [--registry PATH] [--report]` validates
the registry, extracts public data members with a comment/string-safe brace
scan, compares the exact member set per type, and applies `MODULE_RULES`
entries keyed by module. Each entry may declare `required_nested`,
`forbidden_flat`, `removed_headers` and `factories`. The migrated `logging`
entry keeps every current nested-policy, flattened-duplicate and removed
header rule. Validated-config rows require zero public data members, private
immutable storage, no public setters, no `mutable`, a matching
`core::Result<Validated*Config> make_validated_*` declaration and the default
`make_<snake(type)>` factory naming (or an explicit `factories` override).
The report prints modules, types, raw members, validated types, headers and
per-module/per-type counts; exit codes stay 0/1/2.

### D3. Migration without duplicate checks

Delete `quality/logging-config-api.tsv`,
`cmake/check_logging_config_api.py` and
`tests/quality/logging_config_api_gate_test.py` without wrappers. Add
`quality/config-api.tsv`, `cmake/check_config_api.py` and
`tests/quality/config_api_gate_test.py`; update both Python branches of
`tests/CMakeLists.txt`, `cmake/quality_gate_runner.py`, traceability rows
(`logging/config-api` and `logging/validated-config` test ids), docs and
AGENTS/rule pointers. The fixture suite keeps the logging migration coverage
and adds a second module (`metrics` fixture with its own required/forbidden/
removed-header rules), module/header ownership, malformed ADR and validated
factory/public-field failure modes.

### D4. Capability, records and facts

Add `quality/config-api` (4 requirements, 16 scenarios) with traceability and
risk rows (`standard`, floor `100.0`, 16/16 bound), scenario-map/floors,
glossaries, changelog, `docs/architecture.md` and Russian glossary
amendments. Expected facts: capabilities 231 -> 232,
requirements 1 848 -> 1 852, scenarios 5 584 -> 5 600, ADRs 112 -> 113,
archived changes 404 -> 405; headers 630 (577 public + 53 detail), `source_cpp`
274 and CLI tools 23 unchanged.

## Rejected alternatives

- Per-module copied registries and gates (`metrics-config-api`,
  `tracing-config-api`, `chrono-config-api`) would duplicate the parser,
  extractor and validated-type checks and drift over time; one unified
  registry with data-driven module rules keeps one implementation.
- Keeping the logging names with alias wrappers or compatibility scripts would
  leave two public gate/registry names and duplicate CTest/runner entries; the
  migration is executed in one change with old files deleted and all
  references updated.
- A generic gate without module rules would drop the existing nested-policy,
  flattened-field and removed-header checks or force logging constants into
  generic code; the `MODULE_RULES` table preserves every logging rule while
  letting new modules add data-only entries.

## Verification

- `python3 cmake/check_config_api.py --root . --report` reports modules=1,
  types=10, members=30, raw_members=30, validated_types=4, headers=6 for the
  migrated logging rows and per-module counts.
- `python3 tests/quality/config_api_gate_test.py` covers the migrated logging
  tree, a second module rule table, extra/missing/renamed/duplicate/stale
  rows, flattened duplicates, removed headers, malformed ADRs, module/header
  ownership and validated-type public/setter/mutable/factory failures.
- Sequential `scripts/run-quality-gates.sh`, CI tier and both coverage tiers
  pass with `-j 64`, zero failures and only existing named skips; the full
  eight-cell matrix is deferred to the final `app-settings-validation` wave.
- Facts after archive: 19 modules, 630 headers (577 public + 53 detail), 274
  `source_cpp`, 23 CLI tools, capabilities 232, requirements 1 852, scenarios
  5 600, ADRs 113, archived changes 405; unchanged 13 platform contracts and
  19 JSON schemas.
