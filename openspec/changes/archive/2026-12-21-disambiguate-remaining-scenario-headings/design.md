# Design

## Context

Baseline is `HEAD be5b3b7` (2026-12-21, after `test-cycle-performance` and its
ADR 0068) with this change as the only active one. ADR 0067 fixed the two
duplicate scenario headings discovered by wave 2, but a repository-wide scan
of `openspec/specs/**/spec.md` still finds **12 duplicate heading names across
7 capabilities** (each appears twice):

| Capability | Requirement | Duplicate heading |
|---|---|---|
| `sm/manifest` | `LSM manifest validation` | `Existing manifest remains valid` |
| `tracing/examples` | `Perfetto Chrome trace example` | `The example is self-contained` |
| `app/compile-surface` | `The TelemetryCore header is a budgeted declaration surface` | `The header carries no runtime body` |
| `app/compile-surface` | `Built-in TelemetryCore policies are instantiated by the library` | `Built-in policies link without consumer instantiation` |
| `app/compile-surface` | `Built-in TelemetryCore policies are instantiated by the library` | `All four built-in policies are covered` |
| `logging/config-json` | `Log daemon configuration JSON is strict` | `Malformed scalar rejects the document` |
| `hw/can/viewer-session` | `Export is asynchronous and atomic` | `Cancel` |
| `hw/can/viewer-session` | `Session vocabulary is diagnosable and serializable` | `Frame record` |
| `hw/can/viewer-session` | `Session vocabulary is diagnosable and serializable` | `Gap record` |
| `canopen/core` | `A passive monitor advances protocol state in frame order` | `Interleaved nodes` |
| `diagnostics/examples` | `ex_stopwatch_histogram is buildable, runnable, and a CTest smoke test` | `Example runs to exit zero` |
| `diagnostics/examples` | `ex_stopwatch_histogram is buildable, runnable, and a CTest smoke test` | `Example seeds its own data and needs no harness` |

`gen_scenario_map.py` keys rows by `(capability, scenario)` and counts every
heading occurrence in the denominator (4 350); duplicate headings are therefore
unaddressable as separate bindings. None of these 12 headings currently has an
`@scenario` annotation (the affected capabilities are not yet in a wave), so
renaming the second occurrence requires no annotation, test or map update.

## Goals / Non-Goals

**Goals:**

- Rename exactly one occurrence of each of the 12 duplicate headings in the
  seven owning capability specs.
- Preserve requirement prose, requirement names, behavior, first occurrences,
  all other scenarios and total heading count (4 350).
- Leave `quality/scenario-map.tsv` at 433 data rows / 9.95 % and all ratchet
  rows byte-identical; after the change every `(capability, scenario)` key is
  unique and future waves can bind these capabilities without spec cleanup.
- Document the duplicate-free state in `docs/agents/quality-gates.md` and
  `CHANGELOG.md`.

**Non-Goals:**

- No annotation/test binding of the affected capabilities (separate waves).
- No generator change, no new uniqueness gate, no ratchet/floor change.
- No production/header/source/tool/CMake/coverage/compile-budget edits and no
  new ADR (no threshold, budget or decision-policy change).

## Decisions

### D1. Rename only the second occurrence of each duplicate pair

Edit the seven main spec files directly (heading-only edits; no requirement
prose or WHEN/THEN changes). Keep the first occurrence unchanged and give the
second a context-specific unique heading:

| Capability | Requirement | Old heading -> new heading |
|---|---|---|
| `sm/manifest` | `LSM manifest validation` | `Existing manifest remains valid` -> `Manifest without state machines passes LSM validation` |
| `tracing/examples` | `Perfetto Chrome trace example` | `The example is self-contained` -> `Perfetto example is self-contained` |
| `app/compile-surface` | `The TelemetryCore header is a budgeted declaration surface` | `The header carries no runtime body` -> `The TelemetryCore header carries no runtime body` |
| `app/compile-surface` | `Built-in TelemetryCore policies are instantiated by the library` | `Built-in policies link without consumer instantiation` -> `Built-in TelemetryCore policies link without consumer instantiation`; `All four built-in policies are covered` -> `All four TelemetryCore built-in policies are covered` |
| `logging/config-json` | `Log daemon configuration JSON is strict` | `Malformed scalar rejects the document` -> `Malformed daemon scalar rejects the document` |
| `hw/can/viewer-session` | `Export is asynchronous and atomic` | `Cancel` -> `Export cancellation removes the partial file` |
| `hw/can/viewer-session` | `Session vocabulary is diagnosable and serializable` | `Frame record` -> `Frame record round-trips`; `Gap record` -> `Gap record round-trips` |
| `canopen/core` | `A passive monitor advances protocol state in frame order` | `Interleaved nodes` -> `Monitor advances interleaved nodes independently` |
| `diagnostics/examples` | `ex_stopwatch_histogram is buildable, runnable, and a CTest smoke test` | `Example runs to exit zero` -> `Histogram example runs to exit zero`; `Example seeds its own data and needs no harness` -> `Histogram example seeds its own data and needs no harness` |

The first occurrences (`SM manifest carries lightweight state machines`,
`Nested and cross-thread spans example`, `The application header declares the
facade and does not define the runtime`, `The library instantiates the
built-in policies`, `Logger configuration JSON rejects malformed documents`,
`Import is bounded and fault-tolerant`, `Records are typed`, `SDO frames
decode and segmented transfers assemble`, `ex_stopwatch is buildable, runnable,
and a CTest smoke test`) stay unchanged. Requirement prose and scenario
WHEN/THEN steps are copied verbatim except the renamed heading.

**Why direct spec edits and `skip_specs: true`:** OpenSpec 1.14.3 validates a
MODIFIED requirement against the current spec and rejects a renamed scenario
heading as a dropped scenario (`MODIFIED ... omits scenario(s) the current spec
still has`) with no scenario-rename delta form. Since this change has no
requirement or behavior delta — only scenario-id text — `.openspec.yaml` sets
`skip_specs: true` and the heading edits are applied directly to the seven
main specs. The duplicate-heading scan and unchanged counts/map prove the
result; no requirement prose is changed.

### D2. No binding, map or ratchet change

None of the affected headings has an annotation today; the affected
capabilities are not in scenario waves yet. Do not add annotations or tests
here. `quality/scenario-map.tsv` stays at **433 data rows**, global **433 /
4 350 = 9.95 %** (9.9540 %, floor 9.95), residual **3 917**;
`quality/ratchet.tsv` stays at **61 gates** with unchanged floors/targets/ADRs.
After the rename a repository-wide scan must report **0 duplicate scenario
headings** (all 4 350 keys unique per capability), so future waves can bind
these capabilities truthfully.

### D3. Docs and changelog

Add a sentence to the scenario-binding section of
`docs/agents/quality-gates.md`: the remaining duplicate headings in other
capabilities were disambiguated by this change and all 4 350 scenario headings
now have unique `(capability, scenario)` keys (scenario-map unchanged at 433
rows / 9.95 %). Add a `## Unreleased — disambiguate-remaining-scenario-headings`
entry to `CHANGELOG.md` with the 12-heading table/result and verification.
No ADR: this is a spec-id cleanup, not a threshold/budget/policy change; ADR
0067 records the duplicate-heading policy decision.

### D4. Verification

- `openspec validate disambiguate-remaining-scenario-headings --strict`
  (`skip_specs` accepted).
- Duplicate-heading scan over `openspec/specs/**/spec.md` reports 0 duplicate
  names; total scenarios 4 350, requirements 1 525, capabilities 198 unchanged.
- `python3 cmake/gen_scenario_map.py --self-test` and `--root . --check`
  report 433 bound / 9.95 % with all scopes within floors and no unknown
  headings; `quality/scenario-map.tsv` remains 433 data rows.
- `python3 cmake/check_ratchet.py --root .` (61 gates),
  `python3 cmake/check_traceability.py --root .` (198 capabilities),
  `python3 cmake/check_architecture_docs.py --root .`,
  `python3 cmake/check_docs_links.py --root .`,
  `python3 cmake/check_vocabulary.py --root .`,
  `scripts/run-quality-gates.sh`, `openspec validate --archived --strict`
  (347 passed / 0 failed before archive).
- No C++/test/CMake change is expected; do not run heavy coverage/matrix for a
  spec/docs-only diff. If any C++ file appears unexpectedly, stop and run the
  canonical eight-cell `scripts/run-test-matrix.sh -j 64` instead of skipping.
- Archive and refresh facts: `graphify update .`, archive, `python3
  cmake/check_architecture_docs.py --root . --write` twice clean,
  `--check-change-facts` on archived change. Expected facts: all unchanged
  except `archived_changes 347 → 348`; ADRs stay 67.

**Post-archive amendment:** later tree totals after `quick-hygiene-closeout-wave2` are `scenarios` 4 351 and `archived_changes` 349; see [amendment.md](amendment.md).
