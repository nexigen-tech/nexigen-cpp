# Tasks

Immutable validated app/supervision settings, strict fail-closed boundary over
preserved best-effort loaders, validated channel/startup integration, nested
type guardrail support, docs/traceability/tests and generated artifacts: no
global best-effort behavior change/spec break, no new public header/module/
target/CLI/`source_cpp`, no schema/platform-contract change, no threshold/floor
lowering. Requires `config-api-guardrail` (and should land last, after
`com-spool-config-validation`). Rebase `expected-facts.tsv` `before` at each
predecessor archive. This is the **final wave**: it alone runs the full
eight-cell `scripts/run-test-matrix.sh -j 64`. Heavy builds/tests/coverage
sequentially with `-j 64`. Do not touch unrelated dirty files.

## 0. Baseline

- [x] 0.1 Confirm current baseline and cumulative expected facts (before
  predecessors: 231 caps/1 848 reqs/5 584 scenarios/112 ADRs/404 archives; if
  implemented after all prior waves, expected `before` =
  236/1 871/5 676/117/409; after final wave 237/1 876/5 696/118/410). Confirm
  clean tree/facts. Inventory app/supervision settings fields, best-effort
  loader specs/tests, consumers (`Application`, `settings_bootstrap`,
  `TelemetryCore`, `ApplicationSupervision`, `resolve_supervision_channels`,
  `suite_telemetry_profile`, `execution_manager`).

## 1. Validated types, strict boundary and invariants

- [x] 1.1 Add `ValidatedSupervisionSettings` + `make_validated_supervision_settings`
  in existing `supervision_settings.hpp` (private fields/ctor, read-only
  accessors, `to_string`, no public fields/setters, no new header); factory
  rejects non-empty diagnostics, validates override bounds/claim interval
  preserving existing resolution acceptance for valid/empty settings.
- [x] 1.2 Add `ValidatedAppSettings` + `make_validated_app_settings`,
  `validate_app_settings` in existing `app_settings.hpp` (private fields/ctor,
  read-only accessors preserving tracing sharing/JSON/toString, no new header);
  factory rejects any subsystem diagnostics/validated-supervision failure and
  returns atomic result.
- [x] 1.3 Add strict wrappers `load_validated_supervision_settings` and
  `load_validated_app_settings` (local best-effort load then factory; fail
  closed with `SystemError`/`InvalidArgument`, no partial validated out; preserve
  missing-file/default semantics). Do NOT change existing best-effort
  `load_supervision_settings`/`load_app_settings` or subsystem loaders; add
  tests proving best-effort diagnostics/partial behavior and suite profile
  exception remain.

## 2. Channel/startup integration and tests

- [x] 2.1 Add `resolve_supervision_channels(const ValidatedSupervisionSettings&, ...)`
  overload preserving convention/override/run-scope/claim validation/results;
  keep raw overload compatible and test parity for clean settings.
- [x] 2.2 Integrate validated app/supervision boundary in startup:
  `settings_bootstrap`/`Application`/`TelemetryCore` validate settings after
  load/CLI identity/level/pool overrides before policies/supervision; preserve
  exact error codes/diagnostic text; `ApplicationSupervision` uses validated
  supervision; `execution_manager` keeps fail behavior; `suite_telemetry_profile`
  continues best-effort with documented/tested exception.
- [x] 2.3 Add tests: factory valid/invalid/atomic/immutability/copy-sharing,
  strict loader no-partial-output vs best-effort partial, channel parity,
  Application startup/diagnostic/CLI behavior, serialization/to_string/JSON
  parity, existing app/command-line/runtime/supervision tests.

## 3. Guardrail, schemas, capability, ADR/docs and final closeout

- [x] 3.1 Add module `app` rows/rules to unified `quality/config-api.tsv`/
  `check_config_api.py`: `Settings` 8 raw members, `SupervisionSettings` 7,
  `SupervisionSettings::Claim` 3 (extend gate to qualified nested type
  extraction with fixture tests), validated types with factories/no public
  fields; verify prior modules remain valid.
- [x] 3.2 Verify existing `application-config`/`supervision-config` schemas/
  profiles/generated validators/field coverage unchanged and compatible
  (`migration_candidates=0`); no new schema rows; strict validation consumes
  same contract.
- [x] 3.3 Add traceability/risk rows `app/validated-settings` (`standard`, floor
  100.0, 20/20 bound) and annotations for all 20 scenarios; verify
  `openspec validate app-settings-validation --strict` and
  `openspec validate --specs --strict`.
- [x] 3.4 Add ADR 0119 (`0119-app-settings-validation.md`) recording strict
  boundary vs preserved best-effort decision, rejected alternatives
  (global fail-closed loaders, removing diagnostics/loaded fields, new public
  headers) and verification; docs/agents/app-settings-validation.md; update
  app/settings & loader docs/specs, architecture-rules/AGENTS, quality-gates,
  architecture, glossaries, CHANGELOG, facts/overview/Russian doc/amendments.
- [x] 3.5 Archive closeout: archive change, regenerate scenario map/floors
  (5 696 scenarios; 70 gates; risk floors for all 237 capabilities), refresh
  facts twice; verify modules 19, headers 630 (577+53), source_cpp 274, CLI 23,
  capabilities 237, requirements 1 876, scenarios 5 696, ADRs 118, archived
  410; amend predecessors and verify facts.
- [x] 3.6 Final sequential verification (only this wave runs full matrix):
  openspec validations (`--strict`, `--specs --strict`, `--archived --strict`);
  `check_config_api --report`; JSON schema compatibility/generated/field-
  coverage/enforcement gates; app/command-line/runtime/supervision/suite
  profile tests; quality gates; `scripts/validate.sh --tier ci --j 64`; both
  coverage tiers `-j 64`; **canonical full eight-cell
  `scripts/run-test-matrix.sh -j 64`**; temp-copy negative tests (diagnosed
  settings accepted by strict factory, partial output on strict failure,
  best-effort regression/suite profile break, nested guardrail row mismatch,
  channel parity/startup error drift) fail closed; all cells/steps PASS with
  zero failures and only existing named skips; no generated logs committed;
  clean `git status`.

## Fact amendment

See amendment.md for successor archive fact corrections.
