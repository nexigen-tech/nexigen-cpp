# Proposal

## Why

`public-surface-wave2` merged `logging/spam_protection.hpp` into
`include/nexigen/logging/producer.hpp`, growing the public header from 935 to
**1 198 lines**. Rule 7.2 of `docs/agents/architecture-rules.md` sets an
explicit review threshold of ~1 000 lines for a header and requires either a
split or a recorded reason; no reason is recorded for `producer.hpp`.

The header is the hot-path producer pipeline shared by the asynchronous
loggers, so its length makes the hot path harder to review and navigate. The
fix is a mechanical relocation of the anti-spam controller and message hash
into an already-installed logging header, with no behavior, API, ABI,
performance, public-surface or threshold change.

Baseline on clean `HEAD 20a226af` (after `scenario-traceability-soundness`,
ADR 0087): 19 modules, 603 headers (549 public + 54 detail), 249 `src/` `.cpp`,
20 CLI tools, 198 capabilities, 1 533 requirements, 4 381 scenarios, 86 ADRs,
370 archived changes; `producer.hpp` 1 198 lines,
`logging/spam_shard_state.hpp` 49 lines; `public-surface.tsv` 6 rows,
`header_ratio` 1.376, `json-free` 241, closure > 50 = 2.

## What Changes

- **Move the anti-spam hot-path implementation into the existing anti-spam
  state header.** Move `detail::SpamProtection`, its free `detail::to_string`
  overload, `detail::message_hash` and their explanatory comments from
  `include/nexigen/logging/producer.hpp` to
  `include/nexigen/logging/spam_shard_state.hpp` (already a public installed
  logging header in namespace `nexigen::logging::detail`). Keep
  `SpamShardState` first in the destination header, add the required standard
  and `spam_protection_config.hpp` includes there, and prune only includes
  that become unused in `producer.hpp`.
- **Keep the public surface and build graph unchanged.** No new header, no
  path change for consumers (`producer.hpp` remains the include point and
  includes `spam_shard_state.hpp`), no public API/namespace change, no CMake
  file-set or target change, no new public-surface row, and no change to
  `public_headers` 549, `header_ratio` 1.376, `json-free` 241, closure > 50 2,
  definitions-support 10 or namespace exceptions 11.
- **Measure the result.** `producer.hpp` drops to about **937 lines** (below
  the ~1 000 threshold); `spam_shard_state.hpp` grows to about **310 lines**
  (well below it). No function logic, comments' normative meaning, latency
  path, allocation behavior or test expectation changes.
- **Record the decision.** Add ADR **0088**, update
  `docs/agents/architecture-rules.md` refinement log, `docs/adr/README.md`,
  `CHANGELOG.md`, generated facts regions and append-only archive fact
  amendments. No spec delta: `skip_specs: true`, requirements/scenarios stay
  1 533 / 4 381.
- **No production behavior, API, target, threshold or gate change:** no
  `src/` runtime logic, `tools/`, examples or benchmarks edit; no new
  compiled target; no ratchet, coverage, budget or scenario-map change.

## Capabilities

No capability specification changes; this is an internal header-organization
refactor with unchanged observable behavior.

## Impact

- **Performance, latency, memory:** zero runtime effect (0 ns, 0 bytes);
  the same inline code is included by the same translation units, only
  relocated between two installed headers.
- **Headers/tests:** `include/nexigen/logging/producer.hpp`,
  `include/nexigen/logging/spam_shard_state.hpp`; existing logging tests
  continue to include `producer.hpp` (via `logging_test_support.hpp`) and need
  no test-logic changes. No CMake target or `src/logging/CMakeLists.txt` file
  set change (both headers already public).
- **Specs/docs/records:** no spec delta; ADR 0088 + `docs/adr/README.md`;
  `docs/agents/architecture-rules.md` refinement log; `CHANGELOG.md`;
  generated facts regions and Russian overview `.doc`; append-only
  `amendment.md` entries for changed ADR/archive facts.
- **Gates:** `openspec validate split-logging-producer-header --strict`;
  `openspec validate --specs --strict` (198/0);
  `python3 cmake/check_public_surface.py --root .` and `--report`;
  `python3 cmake/check_header_closure.py --root .`;
  `python3 cmake/check_json_free.py --root .`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_detail_privacy.py --root .`;
  `python3 cmake/check_build_budget.py --root .`;
  `python3 cmake/check_ratchet.py --root .`;
  `python3 cmake/check_traceability.py --root .`;
  `python3 cmake/gen_scenario_map.py --root . --check`;
  `scripts/run-quality-gates.sh`; targeted logging tests in COM and COM-free
  builds; canonical sequential eight-cell `scripts/run-test-matrix.sh -j 64`
  and both coverage tiers with `-j 64` (never parallel).
- **Expected facts after archive:** modules 19; headers 603 (549 public + 54
  detail); `source_cpp` 249; CLI tools 20; capabilities 198; requirements
  1 533 unchanged; scenarios 4 381 unchanged; ADRs **86 → 87**; archived
  changes **370 → 371**.
