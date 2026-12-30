# Tasks

## 0. Baseline, inventory and ADR

- [x] 0.1 Confirm the clean planning baseline: facts are 18 modules, 534
  headers (480 public + 54 detail), 274 `source_cpp`, 22 CLI, 248 capabilities,
  1 908 requirements, 5 860 scenarios, 134 ADRs, 426 archived changes; 20
  public headers include `<iox2/iceoryx2.hpp>` directly (19 COM + logging),
  60 public headers reach it transitively, `error.hpp` carries the 12th
  namespace exception, and `com-groups.tsv` has 64 rows (33 vocabulary,
  31 transport). Record the pre-change inventory of public `.handle()` callers
  and raw-iox2 tests/tools (including SM/exec/canview/logging shape helpers).
- [x] 0.2 Add accepted ADR `docs/adr/0136-com-transport-backend-seam.md`
  recording the transport-neutral facade, semantic private backend SPI,
  compile-time `NEXIGEN_COM_BACKEND` selection (`iceoryx2` default, `stub`
  smoke), ownership/capability matrix, type-identity/RTTI rule, public ABI
  break, rejected alternatives (public backend headers, definitions-support
  iox2 header, runtime plugins, full custom IPC now, hiding static link
  dependency) and migration/verification. Update `docs/adr/README.md`.
- [x] 0.3 Refresh OpenSpec spec deltas for `com/transport-backend`,
  `com/compiled-units`, `com/service-management` and
  `quality/public-surface-exception-closure`, and add
  `expected-facts.tsv` with before `18/534/480/54/274/22/248/1908/5860/134/426`
  and after `18/534/480/54/276/22/249/1913/5880/135/427`.

## 1. Transport-neutral public facade and private backend seam

- [x] 1.1 Add `include/nexigen/com/transport_backend.hpp` with only opaque
  handle aliases and namespace-scope backend entry declarations in
  `nexigen::com::backend` (no new public enum/struct/class with serialization
  semantics, no `iox2` include/token). Keep net-zero public surface by retiring
  `include/nexigen/com/variable_payload_type.hpp`; ensure public count stays
  480 (534 total, 54 detail) and `public-surface.tsv` stays zero-row.
- [x] 1.2 Convert public COM types to opaque handles/raw byte views:
  `Node`, `ServiceName`, `WaitSet`, `WaitSetGuard`, `WaitSetAttachmentId`,
  `EventNotifier`, `EventListener`, `RawSubscriber`; then `Sample`, `SampleMut`,
  `SampleMutUninit`, variable samples; then `Publisher`, `Subscriber`, `Client`,
  `Server`, `PendingResponse`, `ServerRequest`, `Field`, `FieldListener`,
  `Event*`, variable ports and E2E/schema wrappers. Remove all public `.handle()`
  accessors and public `iox2` members/constructors; preserve typed zero-copy
  views, placement-new, move semantics and `noexcept`/error contracts.
- [x] 1.3 Implement type descriptors in the public facade: preserve
  `sizeof`/`alignof`, `T::IOX2_TYPE_NAME`/`H` and
  `"__cxx__abi__" + typeid(T).name()` (and `void -> "()"`) wire identity with
  one reviewed `// NX_ALLOW_RTTI COM wire identity` helper; keep ADR 0048
  global COM `-frtti`/COM-free `-fno-rtti` policy unchanged; remove the
  `iox2::TypeNameSpecialization` dependency and document the explicit type-name
  migration.
- [x] 1.4 Move `src/com/pubsub/error_mapping.cpp` and
  `src/com/pubsub/raw_subscriber.cpp` under `src/com/backend/iceoryx2/`, add
  `src/com/backend/iceoryx2/transport_backend.cpp` and
  `src/com/backend/stub/transport_backend.cpp` (exactly two new tracked `.cpp`
  units: `source_cpp` 274 → 276). Keep all 27 error mappings private with
  identical switch/default/`noexcept` behavior; `error.hpp` becomes pure
  vocabulary and the `com/pubsub/error.hpp → iox2` row is removed from
  `cmake/module-namespace-exceptions.tsv` (12 → 11).
- [x] 1.5 Move `logging/iceoryx2_logger.hpp` `query_log_service_shape` behind
  a transport-neutral `com` service-inspection declaration implemented by the
  backend; remove `__has_include(<iox2/iceoryx2.hpp>)`/inline iox2 use while
  preserving `LogServiceShape`, `Iceoryx2Logger`, `Iceoryx2Policy`, config JSON
  keys and public component compatibility names.
- [x] 1.6 Implement the iceoryx2 backend unit with runtime type details
  (`iox2_service_builder_*_set_*_type_details`, fixed/dynamic payload/header
  descriptors, raw sample pointers/handles) so arbitrary user `T`/`H`/`Req`/
  `Resp` need no library-side template instantiation; preserve pub-sub,
  event/WaitSet, request-response, field/blackboard, variable payloads, raw
  service metadata/schema, options/limits, error mapping and meter paths.
  Ensure no `alignas(64)`, new atomic/shard layout or `std::memory_order`
  change is introduced; sample/loan/receive hot paths remain allocation-free
  and lock-free.
- [x] 1.7 Implement the non-production `stub` backend: exports every backend
  symbol without iceoryx2, implements only documented in-process seam-smoke
  behavior (vocabulary/service-name/error plus minimal supported loopback
  subset), fails unsupported transport calls closed with structured
  `com::Error`, uses no threads/shared memory/latency claim, and stays off by
  default.

## 2. CMake selection, packaging and test migration

- [x] 2.1 Add `NEXIGEN_COM_BACKEND` cache string (`iceoryx2` default, `stub`;
  unsupported values fail configure naming allowed values). Fetch/find
  iceoryx2 only for `NEXIGEN_ENABLE_COM=ON` with backend `iceoryx2`;
  `src/com/CMakeLists.txt` selects explicit backend source subdirectories
  instead of glob-importing every `.cpp`; stub configure/build must not
  fetch/require iceoryx2.
- [x] 2.2 Make iceoryx2 a private/link-only dependency of `nexigen_com`:
  remove iceoryx2 include paths/compile definitions from the public target
  interface and consumer compile commands; keep `find_dependency(iceoryx2-cxx)`
  in `nexigenConfig.cmake.in` only for the iceoryx2 COM package and leave it
  empty for stub. Document that static link resolution is not hidden at this
  stage.
- [x] 2.3 Move raw native-handle helpers out of public headers into
  non-installed `tests/` support; update COM/SM/exec/logging/policy/canview
  tests and tools that used `.handle()` or raw iox2 includes, and link
  iceoryx2 explicitly only on backend-specific iceoryx2 tests; keep production
  component sources unchanged.
- [x] 2.4 Update packaging/public-header probes to compile all installed public
  headers and representative component TUs without iceoryx2 include paths,
  assert no iceoryx2 path/define appears in consumer compile commands,
  exercise `-DNEXIGEN_COM_BACKEND=stub` compile/link smoke, and update
  `tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` and packaging
  expectations for the selected backend/private link.

## 3. Gates, specs, tests and records

- [x] 3.1 Add/extend the zero-baseline encapsulation gate covering every
  installed header (public and definitions-support): reject direct/transitive
  `<iox2/...>` includes, `namespace iox2` blocks and non-comment `iox2` tokens,
  naming file/line on fixture failures and failing stale/unclassified cases.
  Update `cmake/check_com_dependencies.py` and `com-groups.tsv` to 64 rows all
  `vocabulary` (64/0), keep `com-vocabulary-baseline.tsv` ceiling 0, update
  `check_module_namespace` expectations to 11 exceptions, and refresh affected
  `header_closure` budgets/`header-cost.tsv` measurements without raising any
  ceiling or budget.
- [x] 3.2 Add `com/transport-backend` main/delta spec (5 requirements /
  20 scenarios) and capability test
  `tests/quality/com_transport_backend_test.py` (≤500 lines, exactly 20
  `@scenario` annotations, registered as `nexigen_com_transport_backend_test`
  in both Python branches with `LABELS "quality" TIMEOUT 120` and
  `SKIP_RETURN_CODE 77`). Cover transport-free installed headers, backend
  selection/fail-closed/stub, iceoryx2 parity, stub smoke/limits, gate/docs/
  facts/verification assertions without weakening existing checks.
- [x] 3.3 Update active specs/tests/traceability for the modified capabilities:
  `public_surface_exception_closure_test.py` (≤500 lines, 20 annotations,
  renamed error-mapping scenario/assertions and retired
  `variable_payload_type.hpp`/new seam header), `wide_header_closure_test.py`
  (12 → 11 exception rows), `com_dependencies_gate_test.py` (64/0 vocabulary),
  `documentation_integrity_test.py`/quality tests/facts fixtures where
  needed; add `com/transport-backend` traceability/risk row (standard 100.0,
  measured 20/20), regenerate scenario map/floors/ratchet and quality summary;
  update `openspec/config.yaml`, AGENTS/README/CHANGELOG, architecture-rules
  refinement log, quality-gates prose and glossary entries.
- [x] 3.4 Update architecture documentation: refresh the Mermaid diagrams in
  `docs/architecture.md` (and Russian overview sources/docs generated copies)
  to show `components -> nexigen::com transport-free facade -> private backend
  seam -> iceoryx2 | stub`, and update active specs/docs/tests for the new
  backend boundary, public ABI/handle migration, type-identity/RTTI rule and
  out-of-scope limitations.
- [x] 3.5 Update Doxygen comments in affected public headers: `/// @brief`,
  `@param`, `@return`, `@tparam` for every moved/changed facade declaration,
  removed handle and new seam/backend-compatible API; ensure no stale
  `iox2` references remain in installed-header prose/comments where they
  imply public API.

## 4. Verification and closeout

- [x] 4.1 Compile and pass 100% of unit tests under Debug, Release
  (`-O3 -march=native -flto` with latency gates), ThreadSanitizer
  (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer
  (`-DNEXIGEN_ENABLE_ASAN=ON`) sequentially with `-j 64`; run both coverage
  tiers, the canonical eight-cell `scripts/run-test-matrix.sh -j 64`, and the
  stub configure/build smoke without iceoryx2; verify zero failures and only
  pre-existing named skips and fresh matrix/coverage evidence.
- [x] 4.2 Run targeted verification sequentially:
  `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier ci`, strict
  OpenSpec validations (`--specs`, `--archived`, change strict), the new
  encapsulation gate + self-tests, `com_dependencies`/module-namespace/
  layering/header-closure/build-budget/public-surface/JSON/RTTI gates,
  packaging smoke and public-header compile probe with iceoryx2 include paths
  removed, COM/event/waitset/request-response/field/variable/schema/raw suites,
  allocation traps and latency benchmarks. Confirm no hot-path allocation,
  copy or latency regression (p999 budgets `com_publish_receive` 688 ns,
  `waitset_try_wait_drain` 6435 ns, `logging_emit_drain` 392513 ns) and no
  public header reaches `iox2`.
- [x] 4.3 Refresh verification evidence and records: update
  `quality/header-cost.tsv` (48 sampled headers, measured date), test-cycle
  evidence if matrix timings change, generated facts/quality summary, TODO
  residual notes (remove the closed 12th namespace exception item if
  appropriate) and active docs so facts stay 18/534/480/54/276/22/249/1913/
  5880/135/427 before archive closeout.
- [x] 4.4 Archive `com-transport-backend-seam` and append exactly one final
  ledger closeout wave with
  `python3 cmake/record_archive_fact_corrections.py --root . --write
  --successor com-transport-backend-seam --date 2026-12-29`: 95 final
  snapshots (989 → 1 084 data rows), zero preflight rows, all successors
  resolving to archives, all repaired historical baselines preserved; run
  `graphify update .`, strict post-archive validations and final static gates,
  and verify the committed worktree is clean.
