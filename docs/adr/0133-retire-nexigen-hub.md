# ADR 0133: Retire the nexigen-hub module, tool and HTTP parser

- **Status:** Accepted
- **Date:** 2026-12-29
- **Deciders:** nexigen-cpp maintainers
- **Related:** ADR 0021, ADR 0041, ADR 0049, ADR 0108, ADR 0122, ADR 0130,
  ADR 0131, ADR 0132

## Context

`nexigen-observe` owns the platform observability console: read-only host
L1/L2 views, suite/application status, metrics, logs, bounded live series,
offline/session views, HTTP/JSON/SSE with auth/TLS and an embedded Web UI.
The older `hub` module and `nexigen-hub` executable duplicated that role while
retaining an installed library target, 13 public headers, nine source units,
its own HTTP/SSE/web-asset implementation, four capability specs, tests,
packaging probes and active documentation. `include/nexigen/core/http_parse.hpp`
and its fuzz harness were introduced for `hub` (ADR 0021) and lose their last
production consumer when `hub` is removed.

## Decision

### H1 — Delete the hub module, executable, tests and package surface

Delete `include/nexigen/hub/**`, `src/hub/**`, `tools/nexigen-hub/**`,
`tests/hub/**`, `tests/packaging/consumer/hub_json.cpp` and the four
`openspec/specs/hub/{discovery,http-api,streaming,web-ui}` capability specs.
Remove `add_subdirectory(src/hub)` from the root CMake, `nexigen-hub` from
`tools/CMakeLists.txt` (target, help test and install rule),
`nexigen_hub`/`nexigen::hub` from `NEXIGEN_EXPORT_TARGETS` and target
properties, `nexigen_hub` from `cmake/link-targets.tsv`, `hub` from
`cmake/layering.tsv`, the hub coverage scope/regex/dependencies from
`cmake/Coverage.cmake` and `cmake/coverage_report.py`, and hub tests/PCH
entries from `tests/CMakeLists.txt`. No compatibility header, alias target or
replacement `/api/*` route is added; the breaking removal is intentional
(pre-release package).

Installed packaging probes switch to retained tools: `nexigen-export` is
installed whenever `NEXIGEN_BUILD_TOOLS=ON`, `nexigen-exec` only in COM builds,
and the packaging smoke/contract checks assert that no hub header, archive,
`nexigen::hub` export target or `nexigen-hub` binary is produced or installed.
Installing `nexigen-observe` is deferred (tool-local, COM/Linux-only and optional).

### H2 — Retire `core/http_parse.hpp` and its fuzz target

Delete `include/nexigen/core/http_parse.hpp`, its `nexigen_core` FILE_SET row,
`tests/fuzz/http_parse_fuzz.cpp`, `tests/fuzz/corpus/http_parse/` and the
`nexigen_http_parse_fuzz` target. Remove the parser from `cmake/Fuzzers.cmake`,
`scripts/run-fuzz-matrix.sh`, `.github/workflows/ci.yml`,
`cmake/check_fuzz_status.py` and active documentation. The fuzz contract is now
five targets: `eds_sdo`, `nxrec_reader`, `mcap_chunk`, `settings_json` and
`schema_descriptor`.

### H3 — Accepted loss of hub-only behavior

`nexigen-observe` remains the sole observability console. The following
hub-only behavior is intentionally retired: COM-free HTTP/SSE/web UI, inotify
discovery over repeatable `--run-dir` roots, and raw file-stream replay of
`stdout.log`, `stderr.log`, `app.jsonl`, `metrics.jsonl`, `traces.jsonl`,
`chrono.jsonl` and `execution_manager.jsonl` per attempt. Observe already reads
durable `execution_manager.jsonl`, `chrono.jsonl`, `sm-audit.log`,
`phmd-faults.log`, `metricsd`/`logd`/`traced` artifacts and sessions, and live
COM channels. No replacement raw-stream route, multi-root flag or COM-free
console is added; any future product need is a separate observe change.

### B1 — Budgets, ratchet retirement and evidence

Measured post-hub values:

- `public_headers` 494 → **480** (13 hub public headers + 1 `http_parse.hpp`
  removed), `header_ratio` 0.946360153256705 → **0.9375** (480 / 512 after
  nine `src/hub/*.cpp` and one tool `.cpp` are removed), and
  `json_reach_share` 1.4 % → **1.5 %** (7 / 480; the seven reachable headers
  stay and the denominator shrinks; `json_direct_carriers` stays 6).
- `header_closure_over_50` stays 0; JSON-free headers 219 → 209;
  header-cost sample/artifact 49 → 48 rows (protocol v1, unchanged 5 000 ms
  bound); tidy baseline 79 rows/244 findings → 77 rows/241 findings;
  configure fixtures drop the hub target/sources; the incremental compile
  sample replaces `src/hub/discovery.cpp` with
  `src/exec/instance/instance_lifecycle.cpp`.
- `quality/build-budget.tsv` rows for `public_headers`, `header_ratio` and
  `json_reach_share` cite this ADR; all three metric names and their new values
  (**480**, **0.9375**, **1.5**) are recorded here.
- `quality/ratchet.tsv` removes the two hub rows (70 → 68) by exact literal
  pairs **`coverage.module hub`** and **`traceability.scenario hub`**.
  `cmake/check_ratchet.py` accepts a removed row only when an Accepted ADR
  under `docs/adr/` contains the exact `<gate> <scope>` pair; missing,
  malformed, partial or non-accepted ADRs still fail closed.
- `quality/traceability-risk.tsv` and `quality/traceability.tsv` drop the four
  `hub/*` capabilities and add `quality/retire-nexigen-hub` at standard floor
  100.0 (20/20 scenarios); risk rows become 247 (critical 103, standard 94,
  low 50). `quality/scenario-map.tsv` is regenerated and
  `gen_scenario_map.py --update-floors` raises stale floors without lowering
  any floor.
- After archive: 18 modules, 534 headers (480 public + 54 detail), 274
  `source_cpp`, 22 CLI tools, 247 capabilities, 1 903 requirements,
  5 840 scenarios, 132 ADRs and 424 archived changes.

### V1 — Verification and frozen history

Static gates, `openspec validate --specs --strict`, packaging/fuzz/coverage
tests, both coverage tiers (`--tier coverage` and `--tier coverage-com`), the
canonical eight-cell Debug/Release/TSan/ASan × COM/COM-free matrix run
sequentially with `-j 64`, and the new 20-scenario
`tests/quality/retire_nexigen_hub_test.py` are the acceptance bar. Historical
ADRs, archived changes, `docs/platform-ideas/` explorations, dated analysis
snapshots and historical archive-fact ledger rows remain frozen; only this
ADR, the new CHANGELOG entry and the archive closeout record are added.

## Alternatives considered

- **Keep the hub module as a stub or deprecated alias** — rejected: it keeps
  dead compile/install surface and a second observability contract with no
  consumer.
- **Keep `nexigen-hub` as a wrapper over `nexigen-observe`** — rejected: it
  preserves a competing binary and installation contract without preserving
  the removed raw-stream/multi-root behavior.
- **Keep `core/http_parse.hpp`** — rejected: no production consumer remains;
  retaining a public parser tied to the deleted `hub/http-api` spec preserves
  dead public surface.
- **Install `nexigen-observe` in this change** — deferred: observe is optional,
  COM/Linux-only and tool-local; adding its install rule expands packaging and
  compatibility beyond this retirement.
- **Retain a COM-free observability console** — deferred: replacing hub's
  COM-free HTTP/SSE/UI and raw-file tailer is a new observe feature, not a
  retirement shim.

## Consequences

The installed package drops from 19 to 18 scored modules and exports no
`nexigen::hub`; `hub` consumers break intentionally with no compatibility
shim. Compile/test/install surface shrinks by 14 public headers, nine library
source units, one tool and the HTTP parser fuzz target. Retained runtime hot
paths, schemas, contracts, configs and `nexigen-observe` behavior are
unchanged. The only budget value that rises is the ADR-backed
`json_reach_share` 1.5 % due to the smaller denominator; no coverage or
traceability floor is lowered.
