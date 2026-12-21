# ADR 0076: Mechanize the objective reviewed layering rules

- **Status:** Accepted
- **Date:** 2026-12-21
- **Change:** `layering-review-rules-gate`
- **Decision:** Add `cmake/check_layering_review_rules.py` as a fail-closed static
  gate with no exception baseline for three `[review]` rules in
  `docs/agents/architecture-rules.md`: library entry points (rule 2.5 subset),
  sibling daemon names (rule 2.8) and bare top-level `detail` namespaces (rule
  3.4). Add its self-test, scenario tests, wiring and documentation updates.
- **Spec:** `quality/module-layering` gains requirement
  `Reviewed layering rules have mechanical gates` with four scenarios
  (`openspec/changes/layering-review-rules-gate/specs/quality/module-layering/spec.md`).
- **Gates:** `openspec validate layering-review-rules-gate --strict`;
  `python3 cmake/check_layering_review_rules.py --root .` and `--self-test`;
  `python3 tests/quality/layering_review_rules_gate_test.py`;
  `python3 tests/quality/validate_script_test.py`;
  `python3 cmake/check_layering.py --root .`;
  `python3 cmake/check_link_graph.py --root .`;
  `python3 cmake/check_module_namespace.py --root .`;
  `python3 cmake/check_architecture_docs.py --root .`;
  `scripts/run-quality-gates.sh`; `scripts/validate.sh --tier ci --j 64`;
  affected quality CTests (`nexigen_layering_review_rules_gate` and
  `nexigen_layering_review_rules_gate_selftest`); canonical coverage tiers and
  the full sequential eight-cell `scripts/run-test-matrix.sh -j 64`.

## Context

After `shrink-module-namespace-exceptions` (ADR 0075) the mechanical layering
gates are stronger: `check_layering`, `check_link_graph` and
`check_detail_privacy` have zero baseline rows, and
`cmake/module-namespace-exceptions.tsv` has 11 shrink-only rows. The baseline
tree has 19 modules, 620 headers (567 public + 53 detail), 249 `src/` `.cpp`
files, 20 CLI tools, 198 capabilities, 1 526 requirements, 4 356 scenarios, 74
ADRs and 358 archived changes. However, `docs/agents/architecture-rules.md`
still marks several objective rules as `[review]`, so a future change can add a
library `int main`, name a sibling daemon from a module, or open a bare
top-level `namespace detail` without any gate failing.

Three objective subsets have zero false positives on the current tree:

- **2.5 (library entry-point subset):** no `int main` and no `main.cpp` /
  `main.cc` under `include/` or `src/`; daemon entry points live under
  `tools/nexigen-*/`.
- **2.8:** library code names no foreign sibling daemon. Comment masking
  removes documentation mentions; the current tree has 12 own-daemon string
  uses (`nexigen-exec` in `exec`, `nexigen-hub` in `hub`, `nexigen-recd` in
  `recorder`) and zero foreign names.
- **3.4:** no top-level bare `namespace detail` outside `nexigen::<module>` in
  `include/` and `src/`; nested module `detail` remains allowed. Current scan:
  zero violations in 875 files.

Some other reviewed rules are partly or fully covered by existing gates and
should state that honestly in their status cell:

- **5.3:** dependency direction for logging/metrics is enforced by the rank
  rule in `cmake/check_layering.py`; taking a sink or meter by reference at
  construction stays `[review]`.
- **7.4:** the global 567-header `public_headers` ceiling is enforced by
  `cmake/check_build_budget.py` with ADR-backed relaxation governance (ADR
  0049); per-change justification in the proposal's Impact section stays
  `[review]`.
- **2.12:** the rank-1 include closure is enforced by `cmake/check_layering.py`
  (rank 1 can include only `core` rank 0 and itself); membership and
  classification of a header as `wire` stay `[review]`.
- **5.2:** the rank gate isolates telemetry modules (rank 3) from lower ranks,
  but which modules own hot paths and the runtime/service telemetry boundary
  remain review judgments, so 5.2 stays `[review]` with that note.

## Decision

### D1. `cmake/check_layering_review_rules.py`

The gate is standard-library Python with `--root`, `--layering` (default
`cmake/layering.tsv`) and `--self-test`. Exit 0 is clean, 1 is a violation and
2 is a missing or invalid input. It has no baseline or exception file and
reports `layering-review-rules: ok (<n> file(s), 3 rule(s) checked)` when clean.

Masking preserves line numbers and offsets. Comments are stripped for every
rule, with raw strings handled and digit separators respected as in
`cmake/check_module_namespace.py`. Rules 2.5 and 3.4 also mask string/char
literals so a literal `"int main("` or `"namespace detail"` is not a false
positive; rule 2.8 keeps string literals so a library string naming a sibling
daemon is caught.

- **Rule 2.5:** scan `include/nexigen/**/*.{hpp,h}` and
  `src/**/*.{cpp,hpp,h,cc}` for `\bint\s+main\s*\(` in fully masked code and
  fail any `main.cpp`/`main.cc` file under `include/` or `src/` (line 1 when no
  main line is detected). Diagnostic:
  `<path>:<line>: rule 2.5: library code defines an entry point`.
- **Rule 2.8:** use the complete reviewed daemon-to-module table below for all
  20 `tools/nexigen-*` directories. Import `TOOL_MODULES` from
  `cmake/check_layering.py` only to cross-check the 11 shared entries; the extra
  entries do not widen detail-include permission. Fail closed (exit 2) on a
  mismatched shared entry, an unknown `tools/nexigen-*` directory or a stale
  table entry. Scan module files under `include/nexigen/<module>/` and
  `src/<module>/` with comments masked and strings kept, matching daemon tokens
  at identifier boundaries. Own wrapping daemon names pass; foreign names fail:
  `<path>:<line>: rule 2.8: module <module> names sibling daemon <daemon>`.
- **Rule 3.4:** parse namespace blocks with a brace-aware scanner over
  `include/nexigen/**` and `src/**` headers/sources, ignoring comments,
  literals, aliases and forward declarations. A `namespace detail` block fails
  unless its enclosing namespace chain is `nexigen::<module>` (or deeper) for a
  module row in `cmake/layering.tsv`. Global `namespace detail`, `nexigen::detail`
  and foreign top-level `detail` fail with
  `<path>:<line>: rule 3.4: bare top-level namespace detail`; nested
  `nexigen::<module>::detail` remains allowed.
- **Summary and output:** one deterministic line per violation in path/line
  order, followed by `layering-review-rules: <n> violation(s)`. No baseline is
  created; the current tree must stay clean.

Daemon ownership table:

| Daemon | Owning module |
|---|---|
| `nexigen-canmon`, `nexigen-canrx`, `nexigen-canrx-hw`, `nexigen-cantx`, `nexigen-cantx-hw`, `nexigen-canvbus`, `nexigen-canview` | `hw` |
| `nexigen-chronod` | `chrono` |
| `nexigen-em`, `nexigen-exec` | `exec` |
| `nexigen-hub` | `hub` |
| `nexigen-logd`, `nexigen-logview` | `logging` |
| `nexigen-metricsd` | `metrics` |
| `nexigen-phmd` | `phm` |
| `nexigen-recd`, `nexigen-export`, `nexigen-videoview` | `recorder` |
| `nexigen-sm` | `sm` |
| `nexigen-traced` | `tracing` |

### D2. Tests and entrypoints

`cmake/check_layering_review_rules.py --self-test` creates a temporary tree
with all 20 `tools/nexigen-*` directories and checks a clean tree, `int main`
in include and src, `main.cpp` in src, a foreign daemon name in a header and a
source, an own daemon name, comment and string-literal masking, nested module
`namespace detail`, top-level `namespace detail` and `nexigen::detail`,
unknown and stale daemon entries, and a missing layering file (exit 2).

`tests/quality/layering_review_rules_gate_test.py` exercises the same cases on
synthetic trees with exact diagnostics and exit codes. Its four assertions bind
the new `quality/module-layering` scenarios with truthful `# @scenario`
annotations: `Library entry point fails`, `Sibling daemon name fails`,
`Bare top-level detail namespace fails` and `Clean tree passes the reviewed-rules gate`.
After the spec delta is merged on archive, `quality/scenario-map.tsv` grows
1 042 → 1 046 data rows and the global share 23.92 % → 23.99 % (1 046 / 4 360;
floor 23.92 unchanged; residual 3 314).

Wiring: `scripts/run-quality-gates.sh` adds `check_layering_review_rules` after
`check_layering`; `scripts/validate.sh` adds a `timed layering_review_rules`
static-gate step (fail-closed, not `gate_filtered`);
`tests/quality/validate_script_test.py` includes the script in `GATE_SCRIPTS`;
`.github/workflows/ci.yml` adds `Check layering review rules` after
`Check module layering`; `tests/CMakeLists.txt` registers
`nexigen_layering_review_rules_gate` (whole tree) and
`nexigen_layering_review_rules_gate_selftest` (script `--self-test` plus the
quality test), with matching exit-77 `Skipped` entries in the Python-absent
branch. `quality/traceability.tsv` adds both CTest names to the
`quality/module-layering` and `quality/definition-of-done` rows.

### D3. Statuses, remaining review rules and docs

`docs/agents/architecture-rules.md` is updated as follows:

- **2.5:** `[now] for library entry points
  (cmake/check_layering_review_rules.py); [review] for daemon main thinness`;
- **2.8:** `[now]` with `cmake/check_layering_review_rules.py` and ADR 0076;
- **3.4:** `[now]` with `cmake/check_layering_review_rules.py` and ADR 0076;
- **5.2:** stays `[review]` with the note that the rank gate isolates telemetry
  modules (rank 3) from lower ranks;
- **5.3:** `[now] for dependency direction (cmake/check_layering.py); [review]
  for taking a sink or meter by reference at construction`;
- **7.4:** `[now] for the 567-header ceiling (cmake/check_build_budget.py, ADR
  0049); [review] for per-change justification in the proposal's Impact
  section`;
- **2.12:** `[now] for rank-1 include closure (cmake/check_layering.py);
  [review] for membership classification`.

Remaining `[review]` rules are 2.1, 2.2, 2.3, 2.4, 2.10, 2.11, 3.3, 4.1, 5.1,
5.2, 6.1, 6.2, 6.3, 8.3, 8.4 and 8.5, plus the partial review parts of 2.5
(daemon main thinness), 2.12 (membership), 5.3 (sink/meter construction), 7.4
(proposal justification) and 7.5 (facades outside `app/application.hpp` and
`app/telemetry_core.hpp`). They require placement or design judgment; in
particular, a rough brace-aware scan of the 567 public headers finds 70 headers
with two or more primary top-level class/struct/union/enum definitions for rule
2.4, and tool mains range from 23 to 1 087 lines, so mechanizing either rule now
would need a large cleanup or an arbitrary threshold.

Documentation: `docs/agents/quality-gates.md` gets the gate-table row, a
`Layering review rules` section (commands, rules, masking, daemon map, CTest
names, CI/validate wiring, ADR 0076) and updated scenario-binding numbers
(1 046 / 4 360 = 23.99 %, floor 23.92, residual 3 314, wave 4 history
retained). `CHANGELOG.md` gets an Unreleased `layering-review-rules-gate`
section.

### Rejected alternatives

- **Add an exception baseline for reviewed-rule violations:** rejected; the
  current tree has zero violations, and a baseline would weaken the fail-closed
  posture. No baseline/exception file is created.
- **Add a line-count threshold on `tools/nexigen-*/main.cpp`:** rejected;
  current tool mains range 23–1 087 lines and a threshold would be arbitrary
  and unrelated to the library entry-point invariant.
- **Mechanize rule 2.4 one-type-per-header now:** rejected; 70 public headers
  have two or more primary top-level type definitions, so it needs a broad
  cleanup or a baseline, neither of which belongs in this gate change.
- **Widen `check_layering.TOOL_MODULES` detail permission to all 20 daemons:**
  rejected; the new map is only for sibling-daemon name detection, and
  `TOOL_MODULES` remains the single authority for allowed tool detail includes
  (11 entries, cross-checked for equality).
- **Gate daemon-main thinness or sink/meter construction by heuristics:**
  rejected; both remain design-review judgments until an objective oracle
  exists.

## Consequences

- Rules 2.5 (entry-point subset), 2.8 and 3.4 become mechanical fail-closed
  gates in hooks, the shared runner, `scripts/validate.sh`, CI and CTest.
- New tooling/tests/docs only: no production header, `src/`, `tools/`, library
  target, module rank, link target, coverage exclusion, compile budget,
  exception table or ratchet threshold changes.
- Tree facts before archive: 19 modules, 620 headers (567 public + 53 detail),
  249 `src/` `.cpp`, 20 CLI tools, 198 capabilities, 1 526 requirements, 4 356
  scenarios, 74 ADRs, 358 archived changes.
- Expected facts after archive: requirements 1 526 → 1 527, scenarios
  4 356 → 4 360, ADRs 74 → 75, archived changes 358 → 359; all other facts
  stay unchanged. `quality/scenario-map.tsv` grows 1 042 → 1 046 rows at
  1 046 / 4 360 = 23.99 % with the floor at 23.92 and residual 3 314. The
  64 ratchet gates stay unchanged.

## Verification

Verification is run sequentially (never two heavy jobs at once):

- `python3 cmake/check_layering_review_rules.py --self-test` passes; `--root .`
  reports `layering-review-rules: ok (875 file(s), 3 rule(s) checked)`.
- `python3 tests/quality/layering_review_rules_gate_test.py` and
  `python3 tests/quality/validate_script_test.py` pass with the new gate wired
  into `scripts/validate.sh`.
- Pre-archive static gates run sequentially: `openspec validate
  layering-review-rules-gate --strict`, `check_layering`,
  `check_link_graph`, `check_module_namespace`,
  `check_architecture_docs --root .` and `--check-change-facts`,
  `check_docs_links`, `check_vocabulary`, `check_complexity --threshold 15`,
  `check_ratchet`, `check_build_budget`, `check_traceability`,
  `report_test_cycle --self-test` and `openspec validate --archived --strict`.
- `scripts/validate.sh --tier ci --j 64`, the two affected quality CTests and
  the full sequential eight-cell `scripts/run-test-matrix.sh -j 64` pass with
  zero failures and only existing named skips; no floors, exclusions or
  budgets change.
- After archive: `graphify update .`, `gen_scenario_map.py --check` regenerates
  `quality/scenario-map.tsv` to 1 046 rows (23.99 %), the generated facts
  regions are rewritten, archived facts are verified and predecessor
  `amendment.md` corrections are appended in the same commit;
  `scripts/run-quality-gates.sh` is green, `openspec list` is empty and
  `git status` is clean after commit.
