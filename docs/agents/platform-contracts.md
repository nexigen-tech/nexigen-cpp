# Platform contracts

Externally visible platform contracts are durable interfaces shared by separate
processes, tools and persisted files. The authoritative rules are rule 8.7 in
`docs/agents/architecture-rules.md`, ADR 0104 and capability
`quality/platform-contracts`; the gate is
`cmake/check_contract_compatibility.py`.

## Scope and kinds

A platform contract is anything another binary, an older persisted file or an
external consumer can observe. Registered kinds are:

- `service-name`: run-scoped iceoryx2 service naming (`Nexigen/<run_id>/...`);
- `pod-wire`: binary status snapshots exchanged between processes;
- `binary-format`: persisted recorder, telemetry spool or offline snapshot
  formats;
- `ipc-protocol`: versioned IPC protocol headers;
- `json-schema`: persisted or manifest JSON settings schemas;
- `metric-catalog`: versioned host-observable metric names/kinds/units/labels
  (`quality/host-metrics.tsv`, ADR 0105);
- `host-fact-model`: versioned canonical host-fact inventory with bridge/observe
  mappings (`quality/host-facts.tsv`, ADR 0106);
- `json-schema-catalog`: versioned external JSON Schema catalog with schema
  files and golden examples (`quality/json-schemas.tsv`, ADR 0107);
- `json-schema-profiles`: versioned validation profile registry
  (`quality/json-schema-profiles.tsv`, marker `schema_profiles N`, ADR 0123);
  its generated owner declaration headers and compiled schema units are paired
  with manifest `production_descriptors 3` and unchanged profile contracts
  (ADR 0126).

Internal C++ headers and implementation details are not registered; only
cross-process, cross-tool or persisted contracts belong in the registry.

## Registry schema

`quality/platform-contracts.tsv` is a strict seven-column TSV:

```tsv
# contract	owner	kind	version	source	marker	adr
suite-channels	com	service-name	1	include/nexigen/com/pubsub/run_scope.hpp	Nexigen/	0104-platform-contracts-compatibility.md
```

- `contract`: unique identifier matching `^[a-z][a-z0-9-]+$`.
- `owner`: a module name whose `include/nexigen/<owner>` directory exists, or
  `tools/<tool>` whose directory exists.
- `kind`: one of `service-name`, `pod-wire`, `binary-format`, `ipc-protocol`,
  `json-schema`, `metric-catalog`, `host-fact-model`, `json-schema-catalog`,
  `json-schema-profiles`.
- `version`: positive integer major contract version.
- `source`: existing repo-relative POSIX file path (no `..`, not absolute).
- `marker`: non-empty exact literal that must appear in `source`.
- `adr`: file name under `docs/adr/` that is Accepted and whose text mentions
  both `platform-contracts` and the contract id.

Blank lines and full-line `#` comments after the header are ignored; empty
fields, surrounding whitespace, duplicate ids and stale rows fail.

## Version and ADR rules

- A new contract row is accepted when its owner, kind, version, source,
  marker and ADR are valid.
- An existing row that changes its version, source, marker, kind, owner or
  ADR must raise `version` above the committed baseline and reference a
  **new** accepted ADR (different from the baseline row ADR) that mentions
  `platform-contracts` and the contract id.
- A version decrease fails explicitly naming the contract, old version and new
  version.
- Removing a contract present in the baseline fails; removal is a breaking
  contract change and requires a new policy ADR rather than a silent delete.
- An unchanged row passes when its source marker still matches.
- The baseline is loaded from `--baseline PATH` or
  `git show <git-ref>:quality/platform-contracts.tsv` (default `HEAD`); an
  absent git baseline skips comparison, while an explicitly supplied
  `--baseline` that is unreadable or malformed exits with a usage/read error
  (exit 2).

## JSON schema catalog synchronization

The `json-schema-catalog` row points at `quality/json-schemas.tsv` and must
carry the same version, source and `schemas_version N` marker as the catalog.
Existing `json-schema` rows whose contract id is also a catalog schema id must
agree on version. `metrics-bridge-config` was migrated by ADR 0109 to version
2, source `schemas/config/metrics-bridge-config.schema.json`, marker
`"x-nexigen-schema": "metrics-bridge-config@2"` and ADR
`0109-json-schema-conformance.md` (payload remains v1-compatible; contracts
are 14 after ADR 0123 added `json-schema-profiles`). Any unregistered legacy `json-schema` row is reported by
`cmake/check_json_schema_compatibility.py --report` as a migration candidate;
migrate it by adding the schema file, golden examples, catalog row, generated
descriptors/parity fixtures and conformance probe without silently changing
the legacy row (`migration_candidates=0` today). Schema files live under
`schemas/` and are governed by `docs/agents/json-schemas.md` and
`docs/agents/json-schema-conformance.md`.

## JSON schema profile registry synchronization

The `json-schema-profiles` row (owner `tools/nexigen-observe`, kind
`json-schema-profiles`, version 1, source `quality/json-schema-profiles.tsv`,
marker `schema_profiles 1`, ADR 0123) synchronizes the profile registry with
the platform-contract registry. `cmake/json_schema_engine.py::parse_profiles`
accepts any positive `# schema_profiles N`; `cmake/check_json_schema_enforcement.py`
requires a unique row whose kind, source, version, marker and accepted ADR
(mentioning `platform-contracts` and `json-schema-profiles`) match the file,
and compares the canonical semantic row map `(schema, profile) ->
(required, allow_empty, lowercase)` against the baseline
(`--baseline PATH` or `git show <git-ref>:quality/json-schema-profiles.tsv`,
default `HEAD`; absent git baseline skips). Changed/added/removed rows require
a higher profile version plus a new ADR-backed contract row; version decrease,
removal, marker drift and malformed headers fail closed. The 26 profile rows
remain at version 1 with unchanged semantics.

## Migration workflow

1. Change the contract implementation and bump its source version marker.
2. Update the registry row: raise `version`, update `source`/`marker` if
   needed, and point `adr` at a new accepted ADR that names the contract and
   `platform-contracts`.
3. Record the breaking change and compatibility/deprecation decision in the
   ADR and the change proposal.
4. Run `python3 cmake/check_contract_compatibility.py --root . --report` and
   `python3 tests/quality/platform_contracts_gate_test.py`.
5. Keep contract-specific golden tests green; the compatibility gate pins
   versions and markers, while golden tests pin payload/format semantics.

## Gate checks

`python3 cmake/check_contract_compatibility.py --root . --report` runs without
a compiler or build tree and exits `0` clean, `1` violation, `2` usage or read
error.

1. **Registry:** strict seven-column parsing, id/owner/kind/version/source/
   marker/adr validation, owner and source path existence, duplicate and
   malformed row rejection.
2. **Markers:** each registered `marker` literal must appear in its `source`;
   drift fails naming contract, source and marker.
3. **ADR:** the ADR exists under `docs/adr/`, is Accepted and mentions
   `platform-contracts` and the contract id.
4. **Baseline:** removed contracts fail; changed existing rows require a
   higher version and a different valid ADR; version decreases fail; new rows
   are accepted with valid ADR and marker; unchanged rows pass.

The gate is registered in `cmake/quality_gate_runner.py`, CTest
(`nexigen_contract_compatibility_gate` and
`nexigen_contract_compatibility_gate_selftest` in both Python branches) and
`quality/traceability.tsv` / `quality/traceability-risk.tsv`. The fixture suite
`tests/quality/platform_contracts_gate_test.py` binds the seven scenarios.

## Review checklist

- [ ] The contract is externally visible (cross-process, cross-tool or
      persisted) and has one registry row with a unique id.
- [ ] `owner`, `kind`, `version`, `source` and `marker` are accurate and the
      marker appears verbatim in the source file.
- [ ] A changed existing row raises `version` and references a new accepted ADR
      naming `platform-contracts` and the contract id; even an ADR-only change
      needs a version bump.
- [ ] No contract row was removed without a new policy ADR.
- [ ] Contract-specific golden tests cover the payload/format semantics.
- [ ] For `json-schema-profiles`, the profile version/marker/ADR match the
      source file and any semantic row change bumps the version with a new
      accepted ADR; enforcement baseline checks fail closed otherwise.
- [ ] `python3 cmake/check_contract_compatibility.py --root . --report`,
      `python3 tests/quality/platform_contracts_gate_test.py` and
      `scripts/run-quality-gates.sh` pass.

## Related records

- `docs/adr/0104-platform-contracts-compatibility.md`
- `docs/adr/0107-json-schema-contracts.md`
- `docs/agents/json-schemas.md`
- `docs/agents/json-schema-conformance.md`
- `docs/agents/json-schema-production-validation.md`
- `docs/agents/json-schema-enforcement.md`
- `docs/adr/0123-shared-json-schema-runtime.md`
- `docs/adr/0126-compiled-schema-data.md`
- `docs/agents/architecture-rules.md` section 8
- `docs/agents/quality-gates.md`
- capability `quality/platform-contracts`
