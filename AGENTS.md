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

## Platform support

The project is Linux-only (ADR 0141, [`docs/platform-support.md`](docs/platform-support.md)):
Tier 1 is Linux x86-64 (CI baseline Ubuntu 24.04 / `gcc:15`, production target
Ubuntu 26.04 LTS, GCC 15.2+ / Clang 18+, CMake 3.28+); Tier 2 is experimental
Linux ARM64 with no CI, latency, ABI or package guarantees; non-Linux hosts are
unsupported and fail closed right after `project(...)`. Default profile is Base
COM-free (`NEXIGEN_ENABLE_COM=OFF`, no Rust/iceoryx2, `-fno-rtti`); Full
COM+iceoryx2 needs Rust/cargo at producer time and `-frtti` while the installed
package is self-contained; `NEXIGEN_COM_BACKEND=stub` is non-production
test-only seam smoke. `openspec/config.yaml` carries the same contract and the
18-module map synchronized by `cmake/check_architecture_docs.py`.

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
- Keep the installed public surface net-zero-or-smaller: a new public header
  must remove/merge an existing public header or carry an ADR naming
  `public_headers` and the new value (ceiling 480 in `quality/build-budget.tsv`).
  One header per behavior-bearing class/entity and per config-api type stays
  mandatory; the inventory-bounded ADR 0122 exception permits small frozen
  value/vocabulary records in their existing owning public header and public
  concepts in one existing concepts header per module (rule 7.4/7.8, ADR 0122).
- Never include another module's `detail/`. If a second module needs it, promote
  it to a public header.
- A test source (`.cpp`/`.hpp` under `tests/` or `tools/*/tests/`) over
  1 500 lines needs a row in `cmake/test-size-budget.tsv`; new over-threshold
  files fail `cmake/check_test_size.py`. Rows are shrink-only: split along
  suite seams into files at or below 1 500 lines, preserving registered CTest
  names and `@scenario` bindings (rule 7.7, ADR 0095). After wave 3 (ADR 0124)
  the registry is `# ceiling 0` with no rows; the gate mechanics remain active
  for future over-threshold test sources.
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
  `docs/agents/json-schema-enforcement.md`, keep generated production outputs
  private (never public/installed or cross-module), and run
  `python3 cmake/check_json_schema_enforcement.py --root . --report` before
  moving parser normalization or allowed-empty cases into generated profile
  helpers. The validation engine is one hand-written private runtime declared
  in existing `include/nexigen/core/json_field.hpp`
  (`nexigen::core::json_schema`) and compiled once in
  `src/core/json_field.cpp`; generated owner headers are declaration-only
  (shared-runtime include/alias, schema markers and declarations) and paired
  private owner `generated/json_schema_validation.cpp` units own the `constexpr`
  descriptor tables and out-of-line `validate_*`/`normalize_*` definitions
  over that runtime (manifest `# production_descriptors 3` with `source`,
  headers ≤800 lines / units ≤8 000 lines, `production_engine_copies=0`;
  ADR 0126). Both paired outputs must not reintroduce an inline engine.
  `quality/json-schema-profiles.tsv` is the versioned
  `json-schema-profiles` platform contract: semantic profile changes require a
  higher `# schema_profiles N` and a new ADR-backed contract row, and
  `check_json_schema_enforcement.py --report` enforces contract sync plus the
  baseline ratchet (`--baseline`/`--git-ref`) and should be run with
  `python3 tests/quality/json_schema_runtime_test.py` (ADR 0123) and
  `python3 tests/quality/json_schema_compiled_data_test.py` plus
  `python3 tests/quality/json_schema_compiled_data_ownership_test.py`
  (ADR 0126/0127). Archived fact drift may be qualified by a legacy
  `amendment.md` or a matching latest row in
  `quality/archive-fact-corrections.tsv` (`# archive_fact_corrections 1`,
  16 columns, append-only, latest row wins, every successor resolves to an
  active change directory or archived change name/suffix); record one full
  snapshot per unresolved archive with `python3
  cmake/record_archive_fact_corrections.py
  --root . --write --successor <slug> --date YYYY-MM-DD` (check mode is
  read-only; malformed/stale/missing corrections or unknown/preflight
  successors fail closed and `--write` refuses while drift remains). The
  generator is a thin CLI facade over
  bounded private `cmake/json_contract_model.py`,
  `json_contract_compiler.py`, `json_contract_render.py` and
  `json_contract_guard.py` modules (helper <=600, facade <=200; split tests
  and support <=500; ADR 0127).
- Quick architecture hygiene (ADR 0129): `cmake/json_contract_render.py`
  imports the single `_ident` helper from `json_contract_model.py`;
  `Timestamp::now()` consults
  `core::fault_injection::fault(FaultPoint::Chrono_clock_gettime)` with no
  public test-only clock-fault global; positive-floor reasons in
  `quality/traceability-risk.tsv` must report current bound/total coverage.
- Low-risk public-surface retirement (ADR 0130): `com/event_time_source.hpp`'s
  `com::detail` declarations live in `com/event/event_header.hpp`,
  `com/event_sequence_tracker.hpp`'s tracker declarations live in
  `com/event/event_consumer.hpp`, and `synchro/detail/sync_faults.hpp` is
  COM-only definitions support; ADR 0130 left `public_headers` at 497 with
  three structural rows, which ADR 0131 then closed to 494 with a header-only
  `cmake/public-surface.tsv`.
- Public-surface exception closure (ADR 0131): `com/error_mapping.hpp` declarations fold into `com/pubsub/error.hpp` with forward-declared `iox2` enums, `core/int128.hpp` and `chrono/domain_map.hpp` consolidate into `chrono/domain_coefficient.hpp`, and `core/json_field.hpp` promotes named `nexigen::core::json_field`/`nexigen::core::json_schema` namespaces; `public_headers` is 494 and `cmake/public-surface.tsv` is header-only with zero data rows.
- Wide header closure wave (ADR 0132): `app/application.hpp` closure is 24 and `app/application_events.hpp` 49 via forward declarations and explicit consumer includes (`application_templates.hpp`, `core/settings_diagnostic.hpp`); `logging/com_logger.hpp` closure is 49 via compiled `ValidatedComLoggerConfig`/builder pimpl and cold helpers; `header_closure_over_50` is 0/0 and `cmake/header-closure-budget.tsv` has 42 rows (no budget raised).
- Hub retirement (ADR 0133): the `hub` module, `nexigen-hub` tool, its specs/tests/packaging probes and orphan `core/http_parse.hpp` with its fuzz target are removed; `public_headers` is 480 (534 total, 54 detail), `header_ratio` 0.9375 (480/512), `json_reach_share` 1.5 % (7/480), fuzz contract is five targets, and `cmake/check_ratchet.py` accepts removed gate/scope rows only through an Accepted ADR naming the exact pair (`coverage.module hub`, `traceability.scenario hub`).
- Documentation record integrity (ADR 0134): the archived `retire-nexigen-hub` `expected-facts.tsv` `before` column is restored to creation commit `676b5ea0` (`19/548/494/54/283/23/250/1942/5956/131/423`), 92 superseded `retire-nexigen-hub-preflight` rows were removed from `quality/archive-fact-corrections.tsv` (`894 → 802` data rows), ledger successors must resolve to active/archived changes, and active TODO/risk/traceability prose reflects post-hub 480/534 headers and 5/10 over-budget test-cycle scopes (matrix wall sum 1213 s); `quality/documentation-integrity` (20 scenarios) guards the record policy.
- Record-integrity closeout repair (ADR 0135): the archived `docs-record-integrity` `expected-facts.tsv` `before` column is restored to `18/534/480/54/274/22/247/1903/5840/132/424` (keeping `after` `18/534/480/54/274/22/248/1908/5860/133/425`); the post-archive freeze check uses modified-only `git diff --name-only --diff-filter=M b2fba659 -- openspec/changes/archive`, and the final ledger closeout leaves 989 data rows (`895 + 94`: 92 `retire-nexigen-hub`, 93 `docs-record-integrity`, 94 `fix-record-integrity-closeout`, zero preflight) with archived facts 18/534/480/54/274/22/248/1908/5860/134/426 and refreshed residual test-cycle evidence (matrix wall sum 1211 s; `debug-com` 228/166, `release-com` 221/163, `tsan-com` 262/203, `asan-com` 265/195, `coverage-com` 382.88/327).
- COM transport backend seam (ADR 0136): installed COM headers (480 public / 534 total / 54 detail) and `logging/com_logger.hpp` are transport-free (0 direct/transitive `iox2` includes or tokens, 64/64 `com-groups.tsv` vocabulary, 0 baseline rows, 11 namespace exceptions); `include/nexigen/com/transport_backend.hpp` is the opaque-handle private SPI, selected at configure time by `NEXIGEN_COM_BACKEND=iceoryx2|stub` (default `iceoryx2`, non-production `stub` fails closed); `src/com/backend/` owns two new units (`source_cpp` 276), public `.handle()` accessors are gone, `variable_payload_type.hpp` retired, public `wire_type_name<T>()` keeps `IOX2_TYPE_NAME`/`void -> "()"`/`__cxx__abi__` under `// NX_ALLOW_RTTI COM wire identity`, `header_ratio` lowered to 0.9339 (480/514), capability `com/transport-backend` binds 20/20, facts are 18/534/480/54/276/22/249/1913/5880/135/427 with 1 084 ledger rows (95 snapshots, zero preflight), the 48-header header-cost sample was refreshed on 2026-12-30 (max median 3 167.9 ms, max p95/max 3 203.5 ms, worst spread 23.8 %), and fresh matrix/coverage evidence leaves 5/10 report-only scopes over budget (matrix wall sum 1307 s; `debug-com` 247/166, `release-com` 240/163, `tsan-com` 283/203, `asan-com` 282/195, `coverage-com` 397.15/327).
- Release-bar evidence calibration (ADR 0137): tracked `quality/release-bar.tsv` is refreshed on current `HEAD` with `python3 cmake/release_bar.py --root . --skip-heavy` against a configured `build-release-com` (2026-12-30: 8 PASS / 0 FAIL / 4 SKIP, `header-cost PASS` for 48 headers with median/p95/worst-spread finite below the 5 000 ms hard bound, values left unnormalized); the compiler-free `nexigen_measurement_calibration_test` validates the exact header, canonical twelve gates in `gates(root, True)` order, three columns per row, PASS/SKIP-only verdicts and one PASS `header-cost` row whose sample count equals the 48-row `cmake/header-cost-sample.txt`, with fixtures rejecting stale 30-header reports and missing/extra/duplicate/reordered/malformed/FAIL rows and no timing assertions; facts are 18/534/480/54/276/22/249/1913/5880/136/428 with 1 180 ledger rows (96 snapshots, zero preflight) and `quality/mutation*.tsv` are documented runtime artifacts in the docs-drift allowlist.
- Test-cycle budget triage (ADR 0138): triaged the 2026-12-30 clean all-PASS matrix (wall sum 1 323 s) and removed the isolated `nexigen_packaging_tests` lock from `nexigen-heavy-com` (kept `nexigen_com_tests`), bounded its nested stub build (`nexigen_com`, `-j 4`, nice 19, `PROCESSORS 32`), isolated the compile-cost probe with `PROCESSORS 64` and fixed the `asan-com` CAN ring-fill race with `PROCESSOR_AFFINITY TRUE` (no assertion/timeout/test-name change); final sequential matrix wall sum 1 249 s (debug-nocom 57/66, debug-com 234/270, release-nocom 55/64, release-com 227/262, tsan-nocom 78/90, tsan-com 268/309, asan-nocom 59/68, asan-com 271/312) and coverage CTest 160.21/185 and 396.13/456 are 10/10 `within`, report-only ceilings unchanged in semantics; facts are 18/534/480/54/276/22/249/1913/5880/137/429 with 1 277 ledger rows (97 snapshots, zero preflight).
- Bundled private iceoryx2 COM package (ADR 0140): raised the CMake minimum
  to 3.28 and declared `FetchContent_Declare(iceoryx2 ... EXCLUDE_FROM_ALL)`;
  `cmake/Iceoryx2Backend.cmake` defines the build-tree wrapper
  `nexigen::_com_backend_iceoryx2` over `iceoryx2-cxx::static-lib-cxx` (linked
  `PRIVATE` by `nexigen_com`), installs only `libiceoryx2_cxx.a` and
  `libiceoryx2_ffi_c.a` under `<libdir>/nexigen/private/` plus root/c/cxx
  license/notice files under `share/doc/nexigen/third-party/iceoryx2/`, and
  generates the installed `nexigen::_com_backend_iceoryx2` block with
  `PATH_VARS CMAKE_INSTALL_LIBDIR` before `nexigenTargets.cmake`; the package
  config has no `find_dependency(iceoryx2-cxx)` and no public iceoryx2
  headers/shared libraries/CMake package files, while the stub package emits
  an empty block and installs no iceoryx2 artifacts. Packaging smoke and
  quality tests assert the new packaging/`com/transport-backend` scenarios,
  and the configure baseline references the nexigen-owned wrapper; current
  facts are 18/534/480/54/276/22/251/1928/5931/142/438 with the 2 704-row
  ledger (198 bundle-iceoryx2-private-config, 204 platform-support-and-build-profiles,
  103 refresh-quality-evidence-hygiene, 208 close-standard-scenario-traceability,
  105 refresh-header-efficiency-evidence and 212 decompose-tool-monoliths
  implementation/archive closeout snapshots, zero preflight).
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
- Construction configs across logging/metrics/tracing/chrono/com/app use
  parse-don't-validate with immutable `Validated*Config`/`Validated*Settings`
  values exposed only through nested `Builder`s, static validated
  `from_json`/`to_json`, and validated settings factories backed by the
  private validation units; the raw construction config DTOs and compatibility
  overloads are retired with no shims (ADR 0120). Policy option values
  (`LoggerPolicyConfig`, `FileLogPolicy`, `RotationConfig`, `ThrottleConfig`,
  `SpamProtectionConfig`, `MetricCapacityConfig`, `HardwareDomainConfig`) and
  best-effort loader snapshots (`logging::{Settings,Sinks,LoggerOptions}`,
  `metrics::{Settings,Settings::Options,Sinks}`,
  `tracing::{Settings,Settings::Options,Sinks}`,
  `chrono::{Settings,Settings::Options}`,
  `app::{Settings,SupervisionSettings,SupervisionSettings::Claim}`) are also
  immutable private-storage classes with read-only accessors, nested builders,
  static JSON factories and module-private staging (`src/<module>/settings_staging.hpp`)
  plus module-owned `with_*`/apply updates (ADR 0121). Read
  `docs/agents/config-api.md` (and the module docs
  `validated-logger-config.md`, `metrics-config-api.md`,
  `tracing-config-api.md`, `chrono-config-api.md`,
  `com-spool-config-api.md`, `app-settings-validation.md`) and run
  `python3 cmake/check_config_api.py --root . --report` plus the JSON schema
  gates before changing a config type or dialect.
- An exception is a dated baseline row with a reason, not a silent include;
  rows only shrink. Do not add a sibling include to finish a feature: extract
  the shared type first.
- Public logger configuration structs live in their owning logger headers and
  compose nested policy values (`LoggerPolicyConfig`, `FileLogPolicy`); canonical
  placement uses `runtime::ThreadSpec worker_thread`/`main_thread` only. Every
  construction-config surface across modules is registered in
  `quality/config-api.tsv` (`# config_api 3`, validated config/policy/loader
  and builder rows) and enforced by `cmake/check_config_api.py`; read
  `docs/agents/config-api.md` (logging specifics in
  `docs/agents/logging-config-api.md`) and run
  `python3 cmake/check_config_api.py --root . --report` before changing a
  config type (rule 7.9, ADR 0114, ADR 0120, ADR 0121).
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
