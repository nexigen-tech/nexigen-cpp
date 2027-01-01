# ADR 0143: Decompose the remaining tool translation-unit monoliths

- **Status:** Accepted
- **Date:** 2027-01-01
- **Deciders:** nexigen-cpp maintainers
- **Change:** `decompose-tool-monoliths`
- **Related:** ADR 0041, ADR 0049, ADR 0080, ADR 0102, ADR 0122, ADR 0138

## Context

Six non-generated production tool translation units exceeded 1,300 lines:
`tools/nexigen-phmd/main.cpp` (2,259), `tools/nexigen-observe/src/live/live_model.cpp`
(2,019), `tools/nexigen-probe/src/probe_service.cpp` (1,854),
`tools/probe-protocol/src/probe_codec.cpp` (1,451), `tools/nexigen-recd/main.cpp`
(1,429) and `tools/nexigen-observe/src/http/http_server.cpp` (1,330). Each mixed
independent concerns (CLI/options, state, telemetry, transport, routing/views,
codecs) in one unit, taxing review, targeted testing, coverage accounting and
incremental compilation. The tool suites, privileged-probe contract and the
eight-cell test matrix behave as a behavior-preserving oracle.

Baseline facts on clean `aac06839` (recomputed on `5a010e8a` after the concurrent
`refresh-header-efficiency-evidence` archive): 18 modules, 534 headers (480
public + 54 detail), 276 `source_cpp`, 22 CLI, 251 capabilities, 1,928
requirements, 5,931 scenarios, 141 ADRs, 437 archived changes; `header_ratio`
ceiling `0.9339` (480 public headers / 514 `.cpp` under `src/` + `tools/`).

## Decision

### D1 — Scope and behavior-preserving seams

Decompose exactly the six tool files over 1,300 lines into private
translation units under each tool directory, keeping every public/tool header,
wire/JSON/HTTP/SSE byte, CLI contract, test name, assertion, `@scenario`
binding and privileged-tool guarantee unchanged. Tool-local private headers use
the `detail` or tool-private namespace and never live under `include/nexigen/`.

| File | Baseline lines | After lines / seams |
|---|---:|---|
| `tools/probe-protocol/src/probe_codec.cpp` | 1,451 | removed; `probe_codec_util.hpp` 241, `probe_codec_frame.cpp` 146, `probe_codec_protocol.cpp` 374, `probe_codec_metrics.cpp` 640, `probe_codec_offline.cpp` 107 |
| `tools/nexigen-probe/src/probe_service.cpp` | 1,854 | 13; `probe_service_impl.hpp` 643, `probe_service_endpoint.cpp` 467, `probe_service_dispatch.cpp` 367, `probe_service_lifecycle.cpp` 400 |
| `tools/nexigen-observe/src/live/live_model.cpp` | 2,019 | 730; `live_model_proc.{hpp,cpp}` 31/610, `live_model_offline.{hpp,cpp}` 22/429, `live_model_views.{hpp,cpp}` 14/424 |
| `tools/nexigen-observe/src/http/http_server.cpp` | 1,330 | 613; `observe_http_router.{hpp,cpp}` 77/522, `observe_http_sse.{hpp,cpp}` 37/112, `observe_http_transport.{hpp,cpp}` 43/265 |
| `tools/nexigen-phmd/main.cpp` | 2,259 | 13; `phmd_options.{hpp,cpp}` 30/185, `phmd_state.hpp` 363, `phmd_telemetry.cpp` 446, `phmd_supervision.cpp` 931, `phmd_runtime.cpp` 556 |
| `tools/nexigen-recd/main.cpp` | 1,429 | 30; `recd_options.{hpp,cpp}` 26/289, `recd_recorder.{hpp,cpp}` 459/118, `recd_transport.{hpp,cpp}` 124/548 |

- `nexigen_probe_protocol` gains the four codec family units; the private
  `probe_codec_util.hpp` holds inline little-endian primitives and cross-family
  struct codec declarations. `probe_codec.hpp` is byte-identical.
- `nexigen_probe_service` gains the endpoint/dispatch/lifecycle units backed by
  the private `probe_service_impl.hpp` state definition; `probe_service.hpp`
  and the privileged-probe contract are unchanged.
- `nexigen_observe_live` gains the proc/scheduling, offline/session, and view
  units; `live_model.hpp` is unchanged. `nexigen_observe_http` gains the
  router, SSE, and transport units; `http_server.hpp` is unchanged and TLS
  on/off compilation is preserved through `NEXIGEN_OBSERVE_TLS` aliases.
- `nexigen-phmd` and `nexigen-recd` keep thin `main.cpp` entry points and use
  tool-private static runtime targets `nexigen_phmd_runtime` and
  `nexigen_recd_runtime` (not installed, no public headers) linked `PRIVATE`
  by both the tool executable and its internal test target; the internal tests
  include private headers instead of textually including `main.cpp`.
- `tests/recorder/recorder_telemetry_test.cpp` scans the deterministic split
  source set (`recd_options.cpp`, `recd_transport.cpp`, `recd_recorder.cpp`,
  `main.cpp`) with every searched marker, slice assertion and `@scenario`
  binding preserved.

### D2 — Build budget, coverage and tidy migrations

- `header_ratio` denominator grows from 514 to 533 `.cpp` files (net +16
  non-main tool units plus retained thin entry files: `probe_codec` split
  -1/+4, `live_model` +3, `http_server` +3, `phmd` +4, `recd` +3). The
  shrink-only ceiling is lowered to `0.9006` (480 / 533) and governed by this
  ADR.
- The `coverage.file tools/nexigen-phmd/main.cpp` row (floor 85.0) is
  retained: the thin entry point measures 7/7 lines (100.0 %) and 2/2 branches
  in the COM coverage tier, above the floor; no ratchet row is removed or
  lowered. Measured coverage: non-COM tools 94.2 % lines / 81.2 % branches
  (2596/2755, 1537/1894), total 96.8 % lines / 86.2 % branches
  (33796/34897, 18999/22028); COM tools 94.0 % lines / 79.5 % branches
  (18923/20134, 11823/14881), total 95.6 % lines / 83.3 % branches
  (71182/74483, 39859/47861). All module/total/branch floors pass.
- `cmake/tidy-baseline.tsv` rows for `tools/nexigen-phmd/main.cpp` and
  `tools/nexigen-recd/main.cpp` (4 rows / 36 findings: 34
  `bugprone-unchecked-optional-access`, 2 `performance-enum-size`) are remapped
  after a real pinned clang-tidy run onto the extracted private files: 6 rows /
  32 findings —
  `tools/nexigen-phmd/phmd_options.cpp` `performance-enum-size` 1,
  `tools/nexigen-phmd/phmd_runtime.cpp` `bugprone-unchecked-optional-access`
  10, `tools/nexigen-phmd/phmd_supervision.cpp` 4,
  `tools/nexigen-phmd/phmd_telemetry.cpp` 6,
  `tools/nexigen-recd/recd_options.cpp` `performance-enum-size` 1 and
  `tools/nexigen-recd/recd_transport.cpp`
  `bugprone-unchecked-optional-access` 10. The `performance-move-const-arg`
  findings in `phmd_telemetry.cpp` were fixed without behavior change; no new
  check row is added, per-check totals stay identical or lower
  (`bugprone-unchecked-optional-access` 34 → 30, `performance-enum-size` 2 → 2)
  and the baseline total moves 77 rows / 241 findings → 79 rows / 237 findings.
  `cmake/check_tidy.py --self-test` and `tests/quality/tidy_gate_test.py` pass;
  `tests/quality/retire_nexigen_hub_test.py` records the refreshed current
  baseline count.

### D3 — Verification evidence

- Targeted tool suites pass: `nexigen_probe_protocol_tests`, explicit probe
  configure with `-DNEXIGEN_BUILD_PROBE=ON -DNEXIGEN_BUILD_TOOLS=ON`
  (`nexigen_probe_core_tests`, `nexigen_probe_l2_tests`,
  `nexigen_probe_service_tests`, `nexigen_probe_cli_tests`,
  `nexigen_probe_build_contract`), observe suites (`live`, `live_collector`,
  `model`, `http`, `guard`, `tls`, `readonly`, `build_contract`,
  `json_schema_conformance`), all `nexigen_phmd_*` suites and all
  `nexigen_recd_*`/`nexigen_recorder_tests` suites.
- Configure-baseline fixtures (`configure-baseline-com.tsv`,
  `configure-baseline-nocom.tsv`) record the new private units and the two
  tool-private runtime targets; `nexigen_configure_equivalence` passes in both
  modes.
- Privileged probe contract: `check_privileged_tools.py --report` and
  `privileged_tools_gate_test.py` pass with the exact capability token set
  `CAP_BPF,CAP_PERFMON,CAP_SYS_ADMIN,CAP_SYS_PTRACE`, no banned tokens, no
  `include/nexigen/` CMake references and no new install entries.
- Every touched/new function passes `check_complexity.py --threshold 12`
  (hard gate 15); `scripts/run-quality-gates.sh` is green.
- Configure-baseline fixture rows added for `nexigen_phmd_runtime`
  (`nexigen-phmd/phmd_options.cpp`, `phmd_telemetry.cpp`,
  `phmd_supervision.cpp`, `phmd_runtime.cpp`) and `nexigen_recd_runtime`
  (`nexigen-recd/recd_options.cpp`, `recd_recorder.cpp`,
  `recd_transport.cpp`); both are tool-private `STATIC` libraries linked
  `PRIVATE` with no installed headers.
- Both coverage tiers pass sequentially (`--tier coverage` non-COM tools
  94.2 %/81.2 %, `--tier coverage-com` COM tools 94.0 %/79.5 %); the explicit
  probe configure/build with `-DNEXIGEN_BUILD_PROBE=ON -DNEXIGEN_BUILD_TOOLS=ON`
  passes all six probe tests; the full eight-cell Debug/Release/TSan/ASan x
  COM/COM-free matrix and `--tier ci` pass sequentially with only existing
  named skips; all touched/new functions pass CCN ≤ 12 and clang-format is
  clean.

## Rejected alternatives

- **Keep a single `main.cpp` that `#include`s fragments** — rejected: it does
  not create real translation-unit boundaries or compilation/coverage benefits.
- **Move tool helpers into a library module** — rejected: it violates the
  tool-local boundary and the public-surface budget (480/534).
- **Duplicate source lists in the internal tests** — rejected: builds diverge
  and test compilation slows; the tool-private runtime targets keep one source
  set.
- **New UI/API abstractions or moving tests out of place** — rejected: the
  change is behavior-preserving and preserves every CTest name/timeout/label/
  mutual-exclusion and `@scenario` binding.
- **Split the next tier of tool files (<1,300 lines)** — rejected as a
  follow-up wave: `probe_types.cpp` (1,257), `probe_cli.cpp` (1,252),
  `nexigen-sm/main.cpp` (1,167), `nexigen-export/main.cpp` (1,089),
  `host_parsers_proc.cpp` (1,085), `bridge_runtime.cpp` (1,067) and smaller
  units stay unchanged here.

## Consequences

- All six files are now focused private translation units (each ≤ ~900 lines,
  most ≤ ~700) with unchanged behavior, public headers (480 public / 534
  total), module map, schemas, contracts and install surface.
- `header_ratio` ceiling is lowered to `0.9006` (480/533); the `coverage.file
  tools/nexigen-phmd/main.cpp` floor stays active at 100 % measured and the
  tidy path rows are migrated as recorded above (79 rows / 237 findings)
  rather than silently dropped.
- The deferred <1,300-line tool files remain candidates for a follow-up wave.
- Records: `expected-facts.tsv` records computed `before` facts with ADR 0143
  present (adrs 142) and expects `archived_changes 437 -> 438` at archive;
  archived 2027-01-01 as `2027-01-01-decompose-tool-monoliths`.
  `quality/archive-fact-corrections.tsv` gained 106 implementation-closeout
  and 106 archive-closeout successor-snapshot rows with successor
  `decompose-tool-monoliths` (2 492 -> 2 598 -> 2 704 rows, zero preflight);
  active quality tests/fixtures that hardcode current facts
  (`adrs` 142, `header_ratio` 0.9006 / 480-533, tidy baseline 79/237) were
  refreshed; `standard_scenario_traceability_test.py` aggregates assertion
  counts across each `DECOMPOSED_TOOL_SOURCES` group so moved tool assertions
  remain guarded; paired Russian overview export regenerated.
