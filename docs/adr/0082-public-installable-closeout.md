# ADR 0082: Public and installable surface closeout

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `public-installable-closeout`
- **Decision:** Close the public/installable surface axis by retiring two
  accidental `cmake/public-surface.tsv` rows (`exec/process/sys_helpers.hpp`
  through demotion to `exec/detail/` and decoupling `hub` onto
  `chrono::Timestamp`; `recorder/video_drain.hpp` by moving the warning hook
  out of `namespace detail`), mechanically verifying the remaining packaging
  scenarios (tools install/skip and incompatible-version rejection), and
  recording the accepted residual floors with precise structural reasons and a
  corrected `quality/public-surface` scenario. No production runtime behavior,
  CMake target type/rank/link/install-set semantics, threshold, ratchet,
  coverage or closure-budget change.
- **Gates:** `openspec validate public-installable-closeout --strict`,
  `openspec validate --specs --strict`,
  `openspec validate --archived --strict`,
  `python3 cmake/check_public_surface.py --root .` and `--self-test`,
  `python3 cmake/check_json_free.py --root .`,
  `python3 cmake/check_build_budget.py --root .`,
  `python3 cmake/check_layering.py --root .`,
  `python3 cmake/check_link_graph.py --root .`,
  `python3 cmake/check_detail_privacy.py --root .`,
  `python3 cmake/check_definitions_support.py --root .`,
  `python3 cmake/check_header_closure.py --root .`,
  `python3 cmake/check_module_namespace.py --root .`,
  `python3 cmake/check_header_prints.py --root .`,
  `python3 tests/quality/install_surface_test.py`,
  `python3 tests/packaging/packaging_contract_test.py`,
  `tests/packaging/smoke_test.sh` in COM and COM-free trees,
  `python3 cmake/check_architecture_docs.py --root .` and `--self-test`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `python3 cmake/check_traceability.py --root .`,
  `python3 cmake/check_ratchet.py --root .`,
  `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`,
  `scripts/run-quality-gates.sh`, the sequential eight-cell matrix and both
  coverage tiers.

## Context

After `docs-truth-and-adr-index` (2026-12-22) the tree had 19 modules, 608
headers (556 public + 52 detail), 249 `src/` `.cpp`, 20 CLI tools, 198
capabilities, 1 532 requirements, 4 374 scenarios, 80 ADRs and 364 archived
changes. `cmake/public-surface.tsv` had 13 rows for 556 public headers, six
with the generic reason `documented public-surface exception`; two of those
were accidental:

- `nexigen/exec/process/sys_helpers.hpp` was public only because `hub` called
  `exec::monotonic_now_ns()`; every other consumer lives inside `exec`, its
  tests or benchmarks. Keeping it public also kept `exec/control/start_report.hpp`
  signature-backed solely through the helper's `StartReport` parameter.
- `nexigen/recorder/video_drain.hpp` was flagged only because it declared a
  nested `namespace detail { warn_video_drain(...) }` hook; the public
  `VideoDrain` class is API by construction.

The packaging smoke script did not check tool installation/skip or incompatible
version rejection, and the ten packaging spec scenarios had no test
annotations; `quality/public-surface` still described a stale dated `1.4`
ratio target that contradicted `quality/header-cost` and
`quality/build-budget.tsv`.

## Decisions

### D1. Decouple `hub` and demote `sys_helpers.hpp` to `exec/detail/`

`src/hub/http_server.cpp`, `src/hub/http_sse_hub.cpp` and the hub SSE test use
a private `monotonic_now_ns()` helper over `nexigen::chrono::Timestamp::now()`
(returning 0 on a failed clock read), dropping the cross-module `exec` include.
`include/nexigen/exec/process/sys_helpers.hpp` moves to
`include/nexigen/exec/detail/sys_helpers.hpp`; every `src/exec`, `tests/exec`
and benchmark include is updated, and `src/exec/CMakeLists.txt` moves the
header from `nexigen_exec_manifest`'s public `FILE_SET HEADERS` to its
`PRIVATE` sources (same target, ownership and links). No shim is kept: the
header was a documented public-surface exception, not supported API.
`tests/quality/fixtures/configure-baseline-{com,nocom}.tsv` were regenerated
through `NEXIGEN_CONFIGURE_BASELINE`.

`cmake/json-free-headers.txt` loses the demoted entry (242 → 241),
`quality/build-budget.tsv` lowers `public_headers` 556 → **555** and
`header_ratio` ceiling 1.394 → **1.391** (555/399 = 1.39098, rounded up at
three decimals; target/date remain `-`/`-`), and `json_reach_share` stays
1.8 % (10/555). Public headers become **555**, detail headers **53**, total
608 unchanged.

Demoting `sys_helpers.hpp` removed the only public declaration that backed
`exec/control/start_report.hpp` in `check_public_surface.py`. `StartReport`
remains a detail-namespace handshake record used only by `exec` helpers and
compiled units, so it joins `cmake/public-surface.tsv` with a precise
structural reason rather than gaining a fake public declaration or moving
another header (which would change the accepted header counts).

### D2. Remove the `recorder/video_drain.hpp` row without changing `VideoDrain`

The nested `namespace detail` warning-hook block is removed from
`include/nexigen/recorder/video_drain.hpp`; `[[maybe_unused]] void
warn_video_drain(const char* text) noexcept;` is declared in
`nexigen::recorder` with an `@internal` cold-path note. `VideoDrain::warn_once`,
`src/recorder/video_drain_warning.cpp` and the direct call in
`tests/recorder/video_drain_test.cpp` follow the same namespace. The public
`VideoDrain` class, path and behavior are unchanged; the header is now public
namespace API by construction and its `public-surface.tsv` row is deleted.
No header count or budget changes from this step.

### D3. Packaging contract verification and scenario annotations

`tests/packaging/smoke_test.sh` reads `NEXIGEN_BUILD_TOOLS` from the build
cache and asserts `$PREFIX/bin/nexigen-exec` and `$PREFIX/bin/nexigen-hub`
are executable when ON and absent when OFF. It adds a negative
`tests/packaging/version_check/CMakeLists.txt` fixture using
`find_package(nexigen 0.2 CONFIG REQUIRED)` and asserts configuration fails
with a diagnostic naming `nexigen` and `0.2`, while the existing consumer and
public-header builds keep checking the successful `0.1` discovery. The script
also checks the required core/chrono/logging/metrics/tracing/diagnostics/app/
exec/hub public header modules, and runs the `nexigen_consumer` link check in
both COM modes.

`tests/packaging/packaging_contract_test.py` is a stdlib, configure-only CTest
(`nexigen_packaging_tests`, registered inside `if(NEXIGEN_COMPLEXITY_PYTHON)`
with the Python-absent exit-77 skipped fallback) that reuses the build tree's
nlohmann source and configures temporary COM-free trees with tools ON and OFF.
Tools ON must generate `tools/cmake_install.cmake` with install rules for both
tools and list both in target help; tools OFF must omit the file and targets.

The nine scenarios checked by the smoke script and the one checked by the
contract test are annotated with their exact `packaging` headings at their real
assertions. `cmake/gen_scenario_map.py` accepts top-level capabilities without
a slash so `packaging` annotations participate; after regeneration the map is
**1 070 / 4 374 = 24.46 %** (floor 23.92 unchanged, residual 3 304, 64 ratchet
gates unchanged). `nexigen_packaging_tests` joins the `packaging` traceability
row.

### D4. Accepted floors, precise reasons and spec correction

The four remaining generic `public-surface.tsv` reasons are replaced with the
structural reasons recorded in `docs/agents/quality-gates.md` and the design:
`com/event_sequence_tracker.hpp`, `com/event_time_source.hpp`,
`core/int128.hpp` and `core/json_field.hpp`; all deadlines remain
`2027-03-31`. `quality/public-surface` receives one MODIFIED requirement delta
removing the stale dated 1.4 target and aligning the ratio scenario with the
reference-ceiling semantics of `quality/header-cost` and
`quality/build-budget.tsv`; requirement and scenario counts stay
1 532 / 4 374.

Accepted residual floors after this change:

- **Public-surface rows:** 12 rows for 555 public headers (including the
  `start_report.hpp` row exposed by D1); each carries a structural reason and
  a dated deadline.
- **Definitions-support headers:** 10 rows, 3 `both` and 7 `com_only`.
- **Namespace exceptions:** 11 rows.
- **Closure > 50:** 2 public headers (`app/application_events.hpp` 70,
  `logging/iceoryx2_logger.hpp` 63; CAN bridge closures 43 each).

`docs/adr/README.md` indexes this ADR; `docs/agents/quality-gates.md` and
`docs/agents/architecture-rules.md` (rule 7.4 plus a dated refinement-log
entry) carry the current values; active docs, generated facts regions, the
paired Russian `.doc` and `CHANGELOG.md` are updated.

### D5. Closeout and verification

Targeted static gates and packaging tests run before builds. Because headers
and CMake ownership changed, the sequential eight-cell test matrix and both
coverage tiers run with `-j 64` (never in parallel). Closeout runs
`graphify update .`, archives the change, regenerates the scenario map
(1 070 / 4 374 = 24.46 %) and generated facts regions (19 modules, 608 headers
= 555 public + 53 detail, `source_cpp` 249, CLI tools 20, capabilities 198,
requirements 1 532, scenarios 4 374, ADRs 81, archived changes 365), refreshes
the Russian `.doc`, and amends predecessor archives for the changed facts
(`headers_public` 555, `headers_detail` 53, `adrs` 81, `archived_changes`
365).

## Alternatives rejected

- Chasing zero definitions-support rows, namespace exceptions or closure > 50
  headers: those are accepted architectural floors (template definitions
  support, forward declarations that keep closure low, template/class bodies);
  removing them would add support headers or raise closure budgets without a
  measured payoff.
- Adding definitions-support rows, a compatibility shim for `sys_helpers.hpp`,
  or a fake public declaration to keep `start_report.hpp` signature-backed.
- Weakening or removing any gate, floor or ratchet; changing production
  runtime behavior, new public types, or CMake target semantics.
- Hand-editing configure-baseline fixtures instead of regenerating them via
  CMake.
- Annotating packaging scenarios not actually asserted by the tests, or
  duplicating the `Tools are installed` annotation in both files.
