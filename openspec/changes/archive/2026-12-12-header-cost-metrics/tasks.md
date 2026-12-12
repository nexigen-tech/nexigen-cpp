# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). The gates run without a build
tree; the cost measurement needs one (`build-release-com`).

## 1. Shared closure helper

- [x] 1.1 Move the project-include closure walk out of `check_json_free.py` into a small shared module (for example `cmake/header_graph.py`) and import it from `check_json_free.py`; verify the json-free gate reports the same 31 headers and the same chains before and after.
- [x] 1.2 Reuse the helper in `check_build_budget.py`; verify the budget check still passes and prints the same fan-in and public-header numbers as before the move.

## 2. The two causal metrics

- [x] 2.1 Implement `json_reach_share` in `check_build_budget.py` (public headers whose closure reaches `nlohmann/json.hpp`, as a percentage) with ceiling, shrink-only and dated-target handling; verify it reports **402 / 570 = 70.5 %** on the current tree.
- [x] 2.2 Implement `header_closure_over_50` (count of public headers with closure > 50) with the same rules; verify it reports **23** on the current tree.
- [x] 2.3 Add `json_reach_share` (ceiling 70.5, target 40, date 2027-06-30) and `header_closure_over_50` (ceiling 23, target 12, date 2027-06-30) to `quality/build-budget.tsv`; verify the budget gate passes and fails when either ceiling is exceeded or not lowered.
- [x] 2.4 Strip the target and the date from the `header_ratio` row (`-`,`-`) and remove its dated enforcement; verify the gate no longer fails on 1.4 and still fails above the ceiling and below it without lowering.
- [x] 2.5 Extend the budget self-test with a reference row, a JSON-share violation, a closure-count violation and both monotonicity failures; verify `check_build_budget.py --self-test` passes in CI and locally.

## 3. Sampled include cost

- [x] 3.1 Create `cmake/header-cost-sample.txt` with 24 headers (one per module plus the six recorded heavy headers: `app/detail/application_impl_definitions.hpp`, `app/detail/application_impl.hpp`, `app/policies/iceoryx2_policy.hpp`, `app/telemetry_core.hpp`, `metrics/meter.hpp`, `exec/instance/detail/instance_stop.hpp`); verify each path exists and no sample is a `detail/`-only header without a reason.
- [x] 3.2 Implement `cmake/measure_header_cost.py --build-dir <dir> --output quality/header-cost.tsv` (three runs per header; median recorded, hard bound checked against the maximum; compiler and semantic front-end flags recorded) and produce the initial TSV; verify the numbers are consistent with the series measurements (0.07–4.5 s range).
- [x] 3.3 Add a `header-cost` row to `cmake/release_bar.py` that runs the measurement into a temporary file and fails when the tool fails or a sample exceeds the 5 000 ms hard bound; verify the release bar reports the row and passes on the current tree.

## 4. Docs, records, close

- [x] 4.1 Write `docs/adr/0030-header-cost-metrics.md` (why the ratio lost its target, the measured history 1.732 → 1.601, the two new metrics and their definitions, the sample and its hard bound, the migration to `json-out-of-line-core` if the target needs it); verify the ADR names the gates so the traceability check accepts it.
- [x] 4.2 Update `docs/agents/quality-gates.md` (budget section: three metrics with definitions, the sample and the release-bar row), `docs/agents/architecture-rules.md` (rule 7.3 wording: fan-in, JSON reachability, closure concentration), `CHANGELOG.md`; verify the vocabulary check passes.
- [x] 4.3 Run `openspec validate header-cost-metrics --strict`, `scripts/run-quality-gates.sh`, `python3 cmake/check_build_budget.py --self-test` and `python3 cmake/release_bar.py`; verify all green and the new rows are reported with their measured values.

## Workflow follow-up

- Archive the change after review (`openspec archive header-cost-metrics`); archiving syncs `quality/header-cost` into `openspec/specs/`.
- Open `json-out-of-line-core` only if the measurements after the metric change show the JSON share target is not reachable by cheaper means.
