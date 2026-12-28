# Proposal

## Why

`nexigen-observe` is now the platform observability application: it owns the
read-only host L1/L2 view, suite/application status, metrics/logs, bounded live
series, offline/session views, HTTP/JSON/SSE and the embedded Web UI. The older
`nexigen-hub` module and `nexigen-hub` executable duplicate that role while
keeping an installed library target, 13 public headers, nine source units, its
own HTTP/SSE/web-asset implementation, four capability specs, tests, packaging
checks and active documentation alive. After the public-surface and wide-header
closure waves, `hub` is the only module whose sole purpose is that superseded
observability console; keeping it costs install surface, compile/test time and
two competing observability contracts.

The retirement is complete rather than a deprecation shim: no compatibility
headers, targets, configuration aliases or replacement `/api/*` routes are
added. `core::http_parse` and its HTTP parser fuzz harness were introduced for
`hub` (ADR 0021) and lose their last production consumer when `hub` is removed,
so they are retired with it as dead public surface. Historical ADRs, archived
changes, dated analysis snapshots and saved platform-idea explorations stay
frozen; active specs, docs, build files, tests and registries move to the
post-`hub` tree.

Baseline on the current working tree
(`python3 cmake/check_architecture_docs.py --root . --show-facts`): 19 modules,
548 headers (494 public + 54 detail), 283 `src/` `.cpp`, 23 CLI tools, 250
capabilities, 1 942 requirements, 5 956 scenarios, 131 ADRs and 423 archived
changes; `quality/build-budget.tsv` records `public_headers` 494,
`header_ratio` 0.946360153256705 and `json_reach_share` 1.4 % (7 / 494).

## What Changes

- **Delete the `hub` library module and installed surface (BREAKING).**
  - Delete `include/nexigen/hub/**` (13 public headers), `src/hub/**` (nine
    `.cpp` units, private headers and `CMakeLists.txt`), the `nexigen_hub`
    static target, its `nexigen::hub` export/install rules and its
    `cmake/link-targets.tsv`/`cmake/layering.tsv` rows.
  - Remove `hub` from `NEXIGEN_EXPORT_TARGETS`, install/export metadata,
    coverage scopes, tool-module maps, tidy/configure fixtures and all active
    quality registries. No shim or compatibility alias is kept.
- **Delete the `nexigen-hub` executable, tests and packaging probes.**
  - Delete `tools/nexigen-hub/main.cpp`, `tests/hub/**`, `nexigen_hub_tests`,
    `nexigen_hub_cli_tests`, `nexigen_hub_help`, and the installed-tool
    references in packaging smoke/contract checks.
  - Delete the `hub_json` installed-consumer probe and remove its target from
    the packaging consumer CMake; keep `nexigen-exec`/`nexigen-export` as the
    installed tool probes (no `nexigen-observe` install rule in this change).
- **Retire the orphan HTTP parser and fuzz target.**
  - Delete `include/nexigen/core/http_parse.hpp`, its `core` header-file entry,
    `tests/fuzz/http_parse_fuzz.cpp`, the `http_parse` corpus, its
    `Fuzzers.cmake` target and CI/fuzz-matrix/status entries; the active fuzz
    contract becomes five targets (CANopen SDO/EDS, nxrec/nxvid, MCAP chunk,
    settings JSON, schema descriptors). Update active docs that reference the
    removed parser/fuzz target.
- **Remove the four `hub` capability specs and update affected contracts.**
  - Delete `openspec/specs/hub/{discovery,http-api,streaming,web-ui}` (4
    capabilities, 44 requirements, 135 scenarios). `docs/specs` is a symlink
    and follows automatically.
  - Update `packaging`, `contracts/shared-contracts`, `app/compile-surface`,
    `quality/coverage`, `quality/definition-of-done`, `quality/module-layering`,
    `quality/public-surface`, `quality/quick-architecture-hygiene`,
    `quality/quality-gates-doc-parity`, `quality/target-ownership` and
    `tools/nexigen-observe` deltas: drop `hub` targets/headers/tools/tool
    examples/consumers, replace the coverage requirement title/scenario, keep
    TODO historical text without an open hub dashboard item, lower public-header
    ceilings to 480, and update fuzz-target wording from six to five.
  - Add capability `quality/retire-nexigen-hub` (5 requirements / 20 scenarios)
    and ADR `0133-retire-nexigen-hub.md` recording the deletion, the acceptance
    of the lost `hub`-only raw-stream/COM-free behavior, the new budget values,
    ADR-backed ratchet-row retirement, and rejected alternatives.
- **Lower/publicize budgets and refresh records.**
  - `quality/build-budget.tsv`: `public_headers` 494 → **480**,
    `header_ratio` 0.946360153256705 → **0.9375** (480 / 512), and
    `json_reach_share` 1.4 → **1.5 %** (7 / 480) citing ADR 0133 because the
    denominator drops while the seven reachable headers stay; direct carriers
    stay 6 and `header_closure_over_50` stays 0.
  - Remove `coverage.module hub` and `traceability.scenario hub` rows from
    `quality/ratchet.tsv` (70 → 68 rows); extend `cmake/check_ratchet.py` with
    an ADR-backed retired-row rule (`0133` must name the exact gate/scope and a
    self-test must cover it). Remove the four `hub/*` risk/traceability rows,
    add the new capability row, regenerate `quality/scenario-map.tsv`, and raise
    stale global/tier floors via `gen_scenario_map.py --update-floors` without
    lowering any floor.
  - Prune the hub header from `quality/header-cost.tsv` and
    `cmake/header-cost-sample.txt` (49 → 48 rows), remove the two
    `tests/hub` rows from `cmake/tidy-baseline.tsv` (80/245 → 78/242), replace
    the `src/hub/discovery.cpp` incremental sample, prune the 10 hub entries
    from `cmake/json-free-headers.txt` (219 → 209), refresh configure-baseline
    fixtures, and update all active tests and generated facts/summary.
- **Remove hub documentation and the TODO item.**
  - Delete `docs/nexigen-hub.md` and `docs/articles/hub.md`; update `mkdocs.yml`,
    `README.md`, `docs/architecture.md` (tables, Mermaid diagrams, process map),
    `docs/project-brief.md`, `docs/project-overview*.md`, `GLOSSARY*.md`,
    `docs/observe.md`, `docs/agents/*`, `docs/articles/platform.md` and
    `docs/articles/logging.md`; remove the hub dashboard open item from
    `TODO.md`. Historical ADRs/archives/dated analysis/exploration snapshots
    stay untouched.
  - Add `quality/retire-nexigen-hub` tests, CTest registration, ADR 0133/index,
    traceability/risk/scenario-map/hash records and single-pass closeout. After
    archive: modules 18, headers 534 (480 public + 54 detail), `source_cpp` 274,
    CLI 22, capabilities 247, requirements 1 903, scenarios 5 840, ADRs 132,
    archived changes 424.

## Capabilities

### New Capabilities

- `quality/retire-nexigen-hub`: complete removal of the `hub` module/tool and
  orphan HTTP parser/fuzz target, updated contracts and packaging, ADR-backed
  ratchet retirement, frozen historical records, refreshed build/traceability
  evidence and final verification (5 requirements, 20 scenarios).

### Modified Capabilities

- `packaging`: installed headers/archives/exported targets and tools install no
  `hub` library/headers/binary; installed tool probes are `nexigen-exec` and
  `nexigen-export`.
- `contracts/shared-contracts`: `hub` is removed from forbidden dependencies
  and the higher-rank consumer list.
- `app/compile-surface`: the built-in policy/link scenario records the lowered
  public-header ceiling 480 instead of 494.
- `quality/coverage`: the `hub` coverage scenario is retired and the remaining
  requirement covers `exec` and every other scored module, with no lowered
  floor.
- `quality/definition-of-done`: the fuzz-matrix requirement/contract moves from
  six targets including the HTTP parser to five remaining targets.
- `quality/module-layering`: the foreign-detail failure example uses a
  remaining module instead of `src/hub/`.
- `quality/public-surface`: the reviewed ratio-target scenario records at most
  480 public headers (at least 97 removals/consolidations).
- `quality/quick-architecture-hygiene`: the TODO top-block scenario no longer
  requires preserving an open `nexigen-hub` dashboard item while retaining the
  historical note and later sections.
- `quality/quality-gates-doc-parity`: active prose authorities record
  `json_reach_share` 1.5 % (7 / 480) and 42 header-closure rows; the parser
  block still names 6 direct carriers.
- `quality/target-ownership`: the wrong-module ownership example uses a
  remaining module instead of `include/nexigen/hub/`.
- `tools/nexigen-observe`: the independence requirement/scenario records that
  no `nexigen-hub`/`nexigen_hub` target, header, or runtime dependency exists
  after retirement while keeping the regression guard.

## Impact

- **Performance/latency/memory:** no runtime hot path changes: no producer,
  logger, metric, tracer, recorder, COM, exec or application loop is changed;
  deleting the hub process and tests removes cold-path HTTP/SSE/tailer code and
  associated build/test time/memory, and deleting `core/http_parse` only removes
  cold header-only helpers. No new `alignas(64)`, atomic, thread, shard or
  `std::memory_order` logic is introduced.
- **Code/build:** deletes 13 public hub headers, 1 public core HTTP parser
  header and 9 `src/hub` `.cpp` units (`source_cpp` 283 → 274); removes the
  `nexigen_hub` target/export and `nexigen-hub` binary/install rule; no new
  module, target, public header or link edge; `public_headers` 494 → 480,
  `header_ratio` 0.946360153256705 → 0.9375, `json_reach_share` 1.4 → 1.5 %
  with ADR 0133, `json_direct_carriers` stays 6, `header_closure_over_50` stays
  0, JSON-free list 219 → 209, `source_cpp` 283 → 274, header-cost sample
  49 → 48, tidy baseline 80/245 → 78/242. The `nexigen-observe` executable
  remains a COM-only build-tree tool and is not installed by this change.
- **Behavior:** `nexigen-observe` remains the sole observability console;
  deleting `nexigen-hub` retires its COM-free run-root file-tailer/HTTP/SSE/UI
  behavior and its repeatable multi-root discovery; `core/http_parse` helpers
  are removed; retained modules/tools/contracts keep their behavior.
- **Tests/quality:** deletes `tests/hub`, hub CTests, `http_parse` fuzz target/
  corpus and packaging hub probes; updates active quality tests/fixtures that
  hardcode 494/548/19/23/5956 facts and the quick-hygiene TODO assertion;
  removes hub ratchet rows only through ADR-backed rule, raises global/tier
  traceability floors by script, and updates generated quality summary and
  architecture facts. Historical ADRs/archives/dated analyses stay
  byte-identical.
- **Specs/records:** removes 4 hub capabilities (44 requirements / 135
  scenarios) and 1 coverage scenario, adds `quality/retire-nexigen-hub`
  (5 requirements / 20 scenarios), adds ADR 0133 (`ADRs` 131 → 132); after
  archive: modules 18, headers 534 (480 public + 54 detail), `source_cpp` 274,
  CLI 22, capabilities 247, requirements 1 903, scenarios 5 840, ADRs 132,
  archived changes 424.
- **Dependencies/gates:** no new external dependency; `nexigen-observe` keeps
  its existing isolated CMake linkage; packaging smoke/consumer/contract tests
  use `nexigen-exec`/`nexigen-export`; static gates, `openspec validate
  retire-nexigen-hub --strict`, both coverage tiers and the sequential
  eight-cell matrix remain the acceptance bar (with `-j 64`, never parallel
  heavy runs).
