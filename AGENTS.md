## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

When the user types `/graphify`, use the installed graphify skill or instructions before doing anything else.

Rules:
- When graphify-out/graph.json exists, run `graphify query "<question>"` before your first grep, search or source-file read for a codebase question, and put this rule in every subagent prompt that explores code. Read raw files only for lines the graph or an earlier read already located. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- Dirty graphify-out/ files are expected after hooks or incremental updates; dirty graph files are not a reason to skip graphify. Only skip graphify if the task is about stale or incorrect graph output, or the user explicitly says not to use it.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
- A committed graphify-out/graph.json is rewritten whole on every build, so a large diff to it in a pull request is expected. Do not flag it as churn or suggest skipping the graph rebuild or its hooks.

## build

- Always build with `-j 64` on this machine: use `scripts/build.sh <build-dir...>` (defaults to `-j 64`) or `cmake --build <build-dir> -j 64`. Do not lower parallelism (`-j 2`, `-j 8`) for local builds.
- This is measured, not guessed: 32 physical cores / 64 threads, 122 GiB RAM. Cold full rebuild at `-j 64`: ~21 s (ASan Debug and Release), ~15 s (LTO); `-j 8` is ~4x slower, while `-j 96/128` give no further gain.
- The rule applies to local builds only; leave CI parallelism in `.github/workflows/ci.yml` (`CMAKE_BUILD_PARALLEL_LEVEL`) unchanged.
- Multiple trees can be built sequentially by one invocation: `scripts/build.sh build-asan-com build-release-com build-verify-lto` or `--all`; per-build logs go to `<build-dir>/build-script.log`.
- **Never run heavy builds or test suites in parallel.** One `-j 64` build/test run at a time, including `scripts/validate.sh --tier coverage`, coverage-com, ASan/TSan/Release matrices, and background jobs. Concurrent `-j 64` compilations can exhaust the 122 GiB RAM + swap and trigger the kernel OOM killer.
- **Full test matrix:** `scripts/run-test-matrix.sh -j 64` runs the canonical eight-cell Debug/Release/TSan/ASan x COM/COM-free matrix from `quality/test-matrix.tsv` sequentially (see `docs/agents/quality-gates.md#full-test-matrix`). `scripts/validate.sh --tier ci` is the faster sequential outer loop, not the full matrix.
- **Change loop order:** after editing C++, run `clang-format -i <changed files>` immediately, then targeted build/tests and static gates; run `validate.sh --tier ci`, coverage tiers or the full matrix only after that fast loop is green. `scripts/validate.sh` fails fast right after static gates/format, before any build or test, so a formatting or gate error never triggers a heavy run.

## Quality gates

- `scripts/install-git-hooks.sh` enables the pre-commit/pre-push hooks
  (`core.hooksPath=.githooks`). Pre-commit formats staged C++ files and runs the
  five fast static gates; pre-push re-runs the gates over the whole tree.
- The shared runner is `scripts/run-quality-gates.sh`; `SKIP_QUALITY_GATES=1`
  bypasses it. Details and the coverage ladder are in
  `docs/agents/quality-gates.md`.
- `scripts/validate.sh --tier coverage` enforces the per-module coverage floors;
  `--tier coverage-com` runs the same gate in the COM tree, where the
  COM-only modules (for example `synchro`) are scored.

## Observability

Design observability in the same step as a new entity or feature, not as a
follow-up after delivery. A change whose observability model is still undecided
is not ready to implement. The rules and named scenarios live in
`docs/observability-embedding.md`; the decision record is
`docs/adr/0005-observability-embedding.md`, and the reference implementation plus
normative contract is `openspec/specs/canopen/observability/spec.md`.

Before a change is considered done:

- Decide the runtime boundary: the runtime/service layer owns the logger and
  meter; data-plane/core modules stay telemetry-free and return structured
  results. Add a purity test when the boundary is easy to erode.
- Name every observable event, its single metric owner, and its one log owner.
  Do not duplicate counters already owned by `com` or `logging`.
- Register instruments before opening a transport; fail startup with the failing
  instrument name instead of running partially instrumented.
- Keep the recording path wait-free: no allocation, formatting, locks, or
  virtual dispatch. Hot-path errors record the metric first, then consult the
  level and the bounded episode gate.
- Pick the applicable `OBS-*` scenarios (`OBS-BOOT`, `OBS-COLD`, `OBS-EDGE`,
  `OBS-HOT-ERR`, `OBS-HOT-MET`, `OBS-SUM`, `OBS-SNAP`, `OBS-SPAN`) and cover
  them with allocation-trap, sanitizer, and benchmark tests.
- Update `GLOSSARY.md`/`GLOSSARY_RUS.md` and the `docs/architecture.md` diagram
  when the change adds a scenario, term, or telemetry path.

## Architecture

Before adding a header to a module, adding an `#include` that crosses a module
boundary, or creating a module, read `docs/agents/architecture-rules.md`.

- Dependencies point to strictly lower-ranked modules only; same-rank includes
  are forbidden. Put a type in the lowest module every user can depend on, and
  put payloads shared by two or more modules in `contracts`, never in the
  implementing module.
- Shared payload vocabulary has one public path in `contracts`; module alias
  headers over `contracts` are forbidden. Implementation-only helpers live in
  `detail/`. A raise of the `public_headers` or `header_ratio` ceiling requires
  an ADR that names the metric and the new value (rule 7.8, ADR 0098).
- Never include another module's `detail/`. If a second module needs it, promote
  it to a public header.
- A test source (`.cpp`/`.hpp` under `tests/` or `tools/*/tests/`) over
  1 500 lines needs a row in `cmake/test-size-budget.tsv`; new over-threshold
  files fail `cmake/check_test_size.py`. Rows are shrink-only: split along
  suite seams into files at or below 1 500 lines, preserving registered CTest
  names and `@scenario` bindings (rule 7.7, ADR 0095).
- Privileged tools are registered exceptions under `tools/` (rule 12.1): one
  row in `cmake/privileged-tools.tsv`, an opt-in option defaulting to `OFF`,
  exact capability set, `read_only=true`, no installed headers, security tests
  and an accepted ADR. Read `docs/agents/privileged-tools.md` and run
  `python3 cmake/check_privileged_tools.py --root . --report` before adding
  privileged behavior (ADR 0102).
- Externally visible platform contracts are registered in
  `quality/platform-contracts.tsv` (rule 8.7): changing an existing row needs
  a version bump and a new ADR naming the contract and `platform-contracts`,
  removal fails, and every source marker must match. Read
  `docs/agents/platform-contracts.md` and run
  `python3 cmake/check_contract_compatibility.py --root . --report` before
  changing a registered contract (ADR 0104).
- Host-observable metric names, kinds, units, source, labels, status and owner
  are registered in `quality/host-metrics.tsv` (rule 8.7): emitted descriptors
  and literals in `tools/nexigen-metrics-bridge` and `tools/nexigen-probe`
  must match the catalog exactly, breaking row changes require a higher
  `# catalog_version N`, and the catalog version/source marker must match the
  `host-metric-catalog` platform-contract row. Read
  `docs/agents/host-metrics-catalog.md` and run
  `python3 cmake/check_host_metrics_catalog.py --root . --report` before
  changing a host metric (ADR 0105).
- External JSON contracts are registered in `quality/json-schemas.tsv` with
  draft 2020-12 schema files under `schemas/` and golden examples under
  `schemas/examples/` (rule 8.7, ADR 0107). Breaking JSON schema changes need
  a higher `version` and a new accepted ADR naming the schema and
  `json-schema-contracts`; the `json-schema-catalog` platform-contract row must
  stay synchronized. Generated build-tree-only C++ descriptors and shared
  Python/C++ parity fixtures/conformance probes are required for every schema
  (ADR 0109). Read `docs/agents/json-schemas.md` and
  `docs/agents/json-schema-conformance.md`, regenerate descriptors with
  `python3 cmake/generate_json_schema_contracts.py --root . --write`, and run
  `python3 cmake/check_json_schema_compatibility.py --root . --report`,
  `python3 cmake/check_json_contract_generated.py --root . --report`,
  `python3 cmake/check_json_schema_field_coverage.py --root . --report` and the
  conformance CTests before changing a registered JSON schema or adding a
  catalog row. Production parser integration uses the private owner-generated
  validators, declared validation profiles/normalizers
  (`quality/json-schema-profiles.tsv`), consumed validation results with
  structured `failure.path`/`failure.keyword` diagnostics and the
  `emitter`/`parser`/`parser-partial` field-coverage manifest/probes (rule
  8.7, ADR 0110/0111); read
  `docs/agents/json-schema-production-validation.md` and
  `docs/agents/json-schema-enforcement.md`, keep generated production headers
  private (never public/installed or cross-module), and run
  `python3 cmake/check_json_schema_enforcement.py --root . --report` before
  moving parser normalization or allowed-empty cases into generated profile
  helpers.
- Host/hardware read-only procfs/sysfs collection lives in the single shared
  tool-only layer `tools/host-facts/` (target `nexigen_host_facts`, namespace
  `nexigen::tools::host`); `nexigen-metrics-bridge` and `nexigen-observe` are
  thin adapters and must not add direct `/proc`/`/sys` opens or parsers.
  Canonical facts and their bridge/observe mappings are registered in
  `quality/host-facts.tsv` (platform contract `host-facts`); breaking row
  changes raise `# facts_version N` and need an ADR. Read
  `docs/agents/host-facts.md` and run
  `python3 cmake/check_host_facts.py --root . --report` before touching host
  collection (rule 3.7, ADR 0106).
- Logger construction uses parse-don't-validate: raw `*Config` structs are
  input DTOs, immutable `Validated*Config` values are created only through
  `make_validated_*_config` factories backed by private
  `src/logging/logger_config_validation.hpp`, loggers/daemon consume validated
  configs while raw overloads delegate compatibly, and the four logger-config
  JSON dialects are registered in `quality/json-schemas.tsv`. Read
  `docs/agents/validated-logger-config.md` and run
  `python3 cmake/check_config_api.py --root . --report` and the JSON schema
  gates before changing logger configs or their JSON dialects.
- Metrics configs follow the same parse-don't-validate pattern (ADR 0115):
  `MetricProviderConfig`, `MetricDaemonConfig` and `Iceoryx2MetricSinkConfig`
  have immutable `Validated*Config` factories backed by
  `src/metrics/metric_config_validation.hpp`, provider capacities compose
  `MetricCapacityConfig capacity`, and `metric-provider-config`,
  `metric-daemon-config` and `iceoryx2-metric-sink-config` are registered JSON
  schemas; read `docs/agents/metrics-config-api.md` and run
  `python3 cmake/check_config_api.py --root . --report` plus the JSON schema
  gates before changing metrics configs.
- Tracing configs follow the same parse-don't-validate pattern (ADR 0116):
  `TracerProviderConfig`, `TraceDaemonConfig` and
  `Iceoryx2TraceSinkConfig` have immutable `Validated*Config` factories backed
  by `src/tracing/tracing_config_validation.hpp`, and
  `tracer-provider-config`, `trace-daemon-config` and
  `iceoryx2-trace-sink-config` are registered JSON schemas; read
  `docs/agents/tracing-config-api.md` and run
  `python3 cmake/check_config_api.py --root . --report` plus the JSON schema
  gates before changing tracing configs.
- Chrono configs follow the same parse-don't-validate pattern (ADR 0117):
  `ProviderConfig` and `TimeBaseDaemonConfig` have immutable
  `ValidatedProviderConfig`/`ValidatedTimeBaseDaemonConfig` factories backed by
  `src/chrono/chrono_config_validation.hpp`, `Provider`/`TimeBasePublisher`/
  `nexigen-chronod` consume validated configs, and
  `chrono-provider-config`/`time-base-daemon-config` are registered JSON
  schemas; read `docs/agents/chrono-config-api.md` and run
  `python3 cmake/check_config_api.py --root . --report` plus the JSON schema
  gates before changing chrono configs.
- COM spool configs follow the same parse-don't-validate pattern (ADR 0118):
  `TelemetrySpoolConfig` has an immutable `ValidatedTelemetrySpoolConfig`
  factory backed by `src/com/telemetry_spool_config_validation.hpp`,
  `TelemetrySpool::open` and spool consumers accept validated configs while the
  raw overload delegates compatibly, and `telemetry-spool-config` is a
  registered JSON schema; read `docs/agents/com-spool-config-api.md` and run
  `python3 cmake/check_config_api.py --root . --report` plus the JSON schema
  gates before changing spool configs.
- App and supervision settings follow the validated boundary (ADR 0119):
  `Settings`/`SupervisionSettings` remain best-effort loader DTOs while
  immutable `ValidatedAppSettings`/`ValidatedSupervisionSettings` factories and
  strict `load_validated_app_settings`/`load_validated_supervision_settings`
  wrappers reject diagnostics/invalid invariants without partial output;
  `resolve_supervision_channels` and `Application`/`TelemetryCore` startup
  consume validated values while raw overloads stay compatible and
  `suite_telemetry_profile` keeps its documented best-effort exception; read
  `docs/agents/app-settings-validation.md` and run
  `python3 cmake/check_config_api.py --root . --report` before changing app
  settings.
- An exception is a dated baseline row with a reason, not a silent include;
  rows only shrink. Do not add a sibling include to finish a feature: extract
  the shared type first.
- Public logger configuration structs live in their owning logger headers and
  compose nested policy values (`LoggerPolicyConfig`, `FileLogPolicy`); canonical
  placement uses `runtime::ThreadSpec worker_thread`/`main_thread` only. Every
  public construction-config data member across modules is registered in
  `quality/config-api.tsv` with module rule tables in
  `cmake/check_config_api.py`; read `docs/agents/config-api.md` (logging
  specifics in `docs/agents/logging-config-api.md`) and run
  `python3 cmake/check_config_api.py --root . --report` before changing a
  config type (rule 7.9, ADR 0112, ADR 0114).
- Check your change with `python3 cmake/check_layering.py` (also part of
  `scripts/run-quality-gates.sh`). Rank, foreign-`detail/` and shim rules are
  mechanical; the rules marked `[review]` in the page are placement judgments the
  gate cannot decide. The decision record is `docs/adr/0015-module-layering.md`.

## Agent skills

### Issue tracker

Issues and specs live as markdown files under `.scratch/<feature-slug>/`. See `docs/agents/issue-tracker.md`.

### Domain docs

Single-context: `GLOSSARY.md` at the repo root plus ADRs in `docs/adr/`. See `docs/agents/domain.md`.

### Monitor tools

A new realtime monitor/viewer tool (another bus or channel) must follow
`docs/agents/monitor-tool-recipe.md`: shared frame loop, pane/step tables,
CCN budget 12 (hard 15), skeleton committed first, tests in CTest and coverage
from day one. After delivery, update the recipe's refinement log.
