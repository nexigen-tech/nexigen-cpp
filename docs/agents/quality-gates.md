# Quality gates

The repository has a set of fast static gates and one measured coverage gate. All
of them already run in CI; this page describes the local wiring so a commit
cannot carry a violation that CI later rejects.

## Install

```sh
scripts/install-git-hooks.sh
```

The installer point `core.hooksPath` at `.githooks/` (no files are copied to
`.git/hooks`), marks the hook scripts executable, and reports any missing tool.
It is idempotent.

## What runs where

| Gate | Script | Scope |
|---|---|---|
| Complexity (CCN ≤ 15) | `cmake/check_complexity.py` | `include/ src/ tests/ tools/ benchmarks/` |
| Naming (PascalCase types) | `cmake/check_naming.py` | tracked C++ sources |
| Result value (`.value()`) | `cmake/check_result_value.py` | tracked C++ sources |
| RTTI policy (production sources + compile mode) | `cmake/check_rtti_policy.py` | production C++ sources under `include/ src/ tools/ examples/ benchmarks/`; project compile commands via `compile_commands.json` |
| JSON field vocabulary | `cmake/check_json_field_vocabulary.py` | `--root .` |
| Safety traceability | `cmake/check_safety_traceability.py` | mandate table |
| Quality ratchet | `cmake/check_ratchet.py` | `quality/ratchet.tsv` |
| Flake policy | `cmake/check_flake_policy.py` | retries, `cmake/quarantine.tsv`, `quality/flake-report.tsv` |
| Capability binding | `cmake/check_traceability.py` | `quality/traceability.tsv` |
| Scenario binding | `cmake/gen_scenario_map.py --check` | `// @scenario` annotations, `quality/scenario-map.tsv` |
| Vocabulary | `cmake/check_vocabulary.py` | `GLOSSARY.md` aliases, `cmake/vocabulary-allowlist.tsv` |
| Build budget | `cmake/check_build_budget.py` | `quality/build-budget.tsv` (five-column baseline/ADR governance, ADR 0049), `quality/foundational-headers.txt` |
| Definitions-support registry | `cmake/check_definitions_support.py` | `cmake/definitions-support.tsv` (strict five-column registry, ADR 0051), `include/nexigen/`, `docs/adr/` |
| Sampled header cost (release bar) | `cmake/measure_header_cost.py`, `cmake/release_bar.py` (`header-cost`) | `cmake/header-cost-sample.txt`, `quality/header-cost.tsv` |
| Latency budget + regression | `cmake/check_latency.py --budget`, `cmake/release_bar.py` (`latency`) | `quality/latency.tsv`, `quality/latency-budget.tsv`, `quality/latency-history.tsv` (nightly artifacts) |
| Module layering | `cmake/check_layering.py` | `cmake/layering.tsv`, `cmake/layering-baseline.tsv`, `quality/shim-budget.tsv` |
| Layering review rules | `cmake/check_layering_review_rules.py` | `include/nexigen/`, `src/`, `tools/nexigen-*` |
| Test scheduling (`RUN_SERIAL` allowlist) | `cmake/check_test_scheduling.py` | `quality/run-serial-allowlist.tsv`, `cmake/TestScheduling.cmake`, test/tool/example CMake files |
| Architecture/documentation facts parity | `cmake/check_architecture_docs.py` | `docs/architecture.md`, `docs/project-brief.md`, `docs/project-overview-rus.md`, `docs/project-overview.md`, `README.md`, `cmake/layering.tsv`, `cmake/link-targets.tsv`, `include/nexigen/`, CMake targets, `openspec/specs/`, `docs/adr/` |
| Docs drift (links, paths, legacy tokens) | `cmake/check_docs_links.py` | active docs (`README.md`, `TODO.md`, `GLOSSARY*.md`, `docs/*.md`, `docs/agents/*.md`, `docs/articles/**/*.md`, `docs/safety/**/*.md`), normative specs (`openspec/specs/**/*.md`; local links + legacy tokens, no path resolution), `cmake/docs-drift-allowlist.txt` |
| Detail privacy | `cmake/check_detail_privacy.py` | `cmake/detail-api-baseline.tsv` |
| Link graph | `cmake/check_link_graph.py` | `cmake/link-targets.tsv`, `cmake/layering.tsv`, `cmake/link-graph-baseline.tsv` |
| JSON-free headers | `cmake/check_json_free.py` | `cmake/json-free-headers.txt` |
| com vocabulary/transport split | `cmake/check_com_dependencies.py` | `cmake/com-groups.tsv`, `cmake/com-vocabulary-baseline.tsv` |
| Header closure budget | `cmake/check_header_closure.py` | `cmake/header-closure-budget.tsv` |
| Header prints | `cmake/check_header_prints.py` | `include/nexigen/` |
| Module namespace | `cmake/check_module_namespace.py` | `include/nexigen/<module>/`, `cmake/module-namespace-exceptions.tsv` |
| Viewer duplication | `cmake/check_viewer_duplication.py` | `tools/nexigen-*/` vs `tools/viewer-common/`, `cmake/viewer-duplication-exceptions.tsv` |
| Public surface | `cmake/check_public_surface.py` | `cmake/public-surface.tsv` |
| Coverage floors | `cmake --build <dir> --target coverage` | per-module line coverage |

`benchmarks/` is part of the complexity contract: the storage benchmark is a
measurement tool, not an exemption. The three runner paths and the MCAP scan
path are decomposed onto `benchmarks/recorder/run_common.hpp` and stay within
the CCN budget.

## Scenario binding ratchet

`python3 cmake/gen_scenario_map.py --root . --check` scans exact
`@scenario <capability>#<Scenario: heading>` annotations under `tests/` and
tool-local `tools/*/tests/` (C++/C++ header `//`, shell/Python `#` comments),
validates capability and scenario names against
`openspec/specs/**/spec.md`, regenerates `quality/scenario-map.tsv`
(header + bound rows, unchanged schema) and enforces every
`traceability.scenario` row in `quality/ratchet.tsv`. Global scope `-` is
required; staged module scopes must name a module present in the specs
(`core`, `canopen`, `exec`, `hw`, `synchro`, later waves), every target must
stay 100 %, and target > floor must carry the configured `2027-03-31` date
(rows whose target equals the floor use `-`). A share below
its floor fails naming the scope/module, measured share and floor; unknown
module scopes, malformed/duplicate rows, unknown capability/scenario
annotations and missing global rows fail too. Staged module shares are
computed from the same parsed spec headings, so one subsystem's annotations
cannot hide a regression or stalled wave in another.

Current after `compile-measurement-calibration` (ADR 0078; on top of ADR 0080): **1 057 / 4 371
scenarios = 24.18 %** globally (floor **23.92** unchanged; target 100 dated
2027-03-31), with module floors `app` 40.82 (109/267), `com` 68.02 (134/197),
`exec` 61.43 (282/459), `metrics` 23.68 (81/342), `logging` 30.22 (120/397),
`chrono` 24.46 (57/233), `core` 8.63 (24/278), `canopen` 8.10 (9/111), `hw`
33.24 (123/370) and `synchro` 100.0 (98/98; target=floor=100, dateless). Wave
4 (ADR 0072) history is retained: it bound **1 042 / 4 356 = 23.92 %**
(measured 23.9210 %) across four complete capabilities
(`hw/can/viewer`, `logging/multi-producer`, `chrono/time-base`,
`exec/logging`) truthfully beside real assertions; the `hw/can/viewer`
bindings live in the existing tool-local `tools/nexigen-canview/tests/` suite,
so the scanner accepts annotations under both `tests/` and `tools/*/tests/`.
`layering-review-rules-gate` adds four truthful `quality/module-layering`
scenarios, moving the global share to **1 057 / 4 371 = 24.18 %** and leaving
the residual **3 314** scenarios staged for later waves. The self-test is registered as CTest
`nexigen_scenario_map_selftest` and covers global/module floor pass and fail,
unknown module scope, target mismatch, dated/dateless target rules, unknown
scenario/capability annotations, tool-local source recording and valid staged
rows. Wave 3 (ADR 0069) bound `exec/app-suite`, `metrics/metric-provider`,
`com/event-system` and `logging/file-logger`, and `enforce-archived-facts`
bound its five `quality/architecture-facts` gate scenarios to the Python gate
tests. Wave 2 (ADR 0066, headings completed by ADR 0067) bound
`com/publish-subscribe`, `app/application`, `exec/process-supervision` and
`app/runtime`, `disambiguate-scenario-headings` renamed the two duplicate
headings and raised the then-current floors to the measured 433 shares, and
Wave 1 (ADR 0064) bound seven capabilities (`core/result`,
`canopen/decoders`, `exec/instance-lifecycle`,
`synchro/{generator,consumer,protocol}`, `hw/can/transport`) truthfully beside
real assertions.

The follow-up `disambiguate-remaining-scenario-headings` renamed the remaining
12 duplicate scenario headings across 7 capabilities (second occurrences only),
so all existing scenario headings now have unique `(capability, scenario)`
keys; with the uniqueness scenario added, all **4 360 scenario headings** are
unique after `layering-review-rules-gate` (wave 4's **4 356** headings plus the
four new scenarios). Duplicate `Scenario:` headings within one capability fail
`gen_scenario_map.py --check` naming the capability, heading and occurrence
count (self-test covered). After `layering-review-rules-gate`,
`quality/scenario-map.tsv` holds **1 046 data rows / 1 046 unique annotations**
(1 042 after wave 4 plus the four reviewed-rules bindings, then 8 from ADR 0080 and 3 from ADR 0078) at **1 057 / 4 371 =
24.18 %** globally (measured 24.18 %, floor **23.92** unchanged) with residual
**3 314**; the ratchet holds **64 gates** (`chrono` added). Wave 4 history:
**1 042 data rows / 1 042 unique annotations** (776 existing plus 266 wave-4
bindings) at **1 042 / 4 356 = 23.92 %** (measured 23.9210 %).

## RTTI policy

```sh
python3 cmake/check_rtti_policy.py --root .
python3 cmake/check_rtti_policy.py --root . \
    --compile-commands build/compile_commands.json --expect-rtti ON
python3 cmake/check_rtti_policy.py --self-test
```

ADR 0048 makes RTTI a build-mode-wide contract: `-fno-exceptions` always;
COM-free builds use `-fno-rtti`, COM-enabled builds use `-frtti` for every
project TU through `nexigen_options`, with no target- or source-local override.
The script has two checks. The **production source scan** inspects tracked C++
sources under `include/`, `src/`, `tools/`, `examples/` and `benchmarks/`
(excluding `build*/`, `.git/`, `_deps/`, `third_party/`, `external/` and
`tests/`), strips comments and string/char/raw literals while preserving line
numbers, and rejects `typeid`, `dynamic_cast`, `type_info`, `bad_cast`,
`bad_typeid` and `#include <typeinfo>`/`"typeinfo"`. Violations print
`path:line: forbidden RTTI construct: <detail>` and exit 1; a clean run prints
the scanned file count. A per-line `// NX_ALLOW_RTTI <non-empty reason>` marker
is the reviewed opt-out; tests are excluded so ABI pins and negative probes can
use `typeid` under the build-mode flag. The **compile-command mode check**
(`--compile-commands PATH --expect-rtti ON|OFF`) parses `compile_commands.json`
(`arguments` or shell `command`), filters project sources under `include/`,
`src/`, `tests/`, `tools/`, `examples/` or `benchmarks/` (excluding build,
`_deps` and third-party entries), requires at least one project TU, and
requires `-frtti` with no `-fno-rtti` for `ON` or `-fno-rtti` with no `-frtti`
for `OFF`; mismatches name the file and flags and exit 1, while missing/invalid
JSON, a bad `--expect-rtti` value or `--expect-rtti` without
`--compile-commands` exit 2. Both checks run together when
`--compile-commands` is given. The source scan runs in
`scripts/run-quality-gates.sh` (and therefore the hooks and
`scripts/validate.sh`) and in the CI static checks; `nexigen_rtti_gate` (source
scan plus compile-command check) and `nexigen_rtti_gate_selftest` run in CTest
with the Python-absent `SKIP_RETURN_CODE 77` fallback, and
`tests/quality/rtti_gate_test.py` covers the failure/success matrix. The
`--self-test` covers both parts with synthetic fixtures.

## Module layering

```sh
python3 cmake/check_layering.py --root .
```

`cmake/layering.tsv` declares one integer rank per module (`module<TAB>rank<TAB>note`).
A file under `include/` or `src/` may include only its own module and strictly
lower-ranked modules; a file under `include/`, `src/` or `tools/` may not include
another module's `detail/` header (a tool may use the `detail/` of the module it
wraps, the installed definitions-support rows in `cmake/definitions-support.tsv`
are allowed support exceptions, and `core/detail` is counted instead of
forbidden). A missing or invalid registry fails the gate closed instead of
using an empty allowlist (ADR 0051). It also rejects a
runtime type or affinity operation declared under `include/nexigen/core/`
(`CpuSet`, `ThreadSpec`, `ThreadApplyReport`, `WorkerThread`, `SpscRingBuffer`,
`ShardPool`, `pin_self`, `self_affinity`); comments are stripped before the
match, so a doc mention is not a violation (ADR 0024). The check prints one
`file:line: ...` line per violation.

Pre-existing violations live in `cmake/layering-baseline.tsv`
(`file<TAB>line<TAB>rule<TAB>include<TAB>deadline<TAB>reason`). A new violation
fails, a baseline row whose violation is gone fails as stale (delete it), and a
row past its deadline fails. `core-detail-count` rows are per-module ceilings;
they may only shrink, a row whose module no longer includes
`nexigen/core/detail/` fails as stale (so the count rule is symmetric: an
include without a row and a row without an include both fail), and a second row
for one module fails as a duplicate. The baseline now holds no rows: the file
contains only its header line. A marked shim header additionally needs a row in
`quality/shim-budget.tsv` (`module<TAB>count<TAB>deadline<TAB>reason`): a module
above its count fails, an unlowered row after a removal fails as stale, and a
non-zero row past its deadline fails. The table starts and ends at zero; adding
a shim is a reviewed, dated edit. The gate runs in `scripts/run-quality-gates.sh`
(and thus both hooks and `scripts/validate.sh`), in CI next to the other static
gates, and as the `nexigen_layering_gate` CTest entry, all with the same inputs.

To add a module, create `include/nexigen/<module>/` and add its row to
`cmake/layering.tsv`; an unranked directory under `include/nexigen/` fails the
check. Changing a rank is a one-line, reviewed edit of the same table. The
decision record is `docs/adr/0015-module-layering.md`.

## Layering review rules

```sh
python3 cmake/check_layering_review_rules.py --root .
python3 cmake/check_layering_review_rules.py --self-test
```

Mechanizes the objective reviewed rules in `docs/agents/architecture-rules.md`
(ADR 0076) with no baseline or exception file: exit 0 is clean, 1 is a
violation, and 2 is a missing or invalid input. Masking strips comments with
raw strings and digit separators handled while preserving line numbers; rules
2.5 and 3.4 also mask string/char literals, whereas rule 2.8 keeps string
literals so a library string naming a sibling daemon is caught.

- **Rule 2.5:** no `int main(` under `include/nexigen/` or `src/`, and no
  `main.cpp`/`main.cc` under `include/` or `src/`; diagnostics name file, line
  and rule (`library code defines an entry point`).
- **Rule 2.8:** module code under `include/nexigen/<module>/` or
  `src/<module>/` may not name a sibling daemon. The complete reviewed map
  covers all 20 `tools/nexigen-*` directories: `hw` owns `nexigen-canmon`,
  `nexigen-canrx`, `nexigen-canrx-hw`, `nexigen-cantx`, `nexigen-cantx-hw`,
  `nexigen-canvbus` and `nexigen-canview`; `chrono` owns `nexigen-chronod`;
  `exec` owns `nexigen-em` and `nexigen-exec`; `hub` owns `nexigen-hub`;
  `logging` owns `nexigen-logd` and `nexigen-logview`; `metrics` owns
  `nexigen-metricsd`; `phm` owns `nexigen-phmd`; `recorder` owns
  `nexigen-recd`, `nexigen-export` and `nexigen-videoview`; `sm` owns
  `nexigen-sm`; and `tracing` owns `nexigen-traced`. The 11 shared entries are
  cross-checked against `check_layering.TOOL_MODULES`; an unknown tool
  directory or stale entry fails closed (exit 2). Own wrapping daemon names
  pass.
- **Rule 3.4:** a `namespace detail` block must be nested under
  `nexigen::<module>` (or deeper) for a module row in `cmake/layering.tsv`;
  global `namespace detail`, `nexigen::detail` and foreign top-level detail
  fail, while nested `nexigen::<module>::detail` remains allowed.

The gate runs in `scripts/run-quality-gates.sh` immediately after
`check_layering`, as a fail-closed `timed layering_review_rules` step in
`scripts/validate.sh`, in CI as `Check layering review rules`, and as CTest
`nexigen_layering_review_rules_gate` (whole tree) and
`nexigen_layering_review_rules_gate_selftest` (script `--self-test` plus
`tests/quality/layering_review_rules_gate_test.py`), with the Python-absent
`Skipped` (exit 77) fallback pair. It reports
`layering-review-rules: ok (864 file(s), 3 rule(s) checked)` on the clean tree.
The decision record is ADR 0076.

## Architecture documentation parity

```sh
python3 cmake/check_architecture_docs.py --root .
python3 cmake/check_architecture_docs.py --root . --check-change-facts <dir>
```

The gate checks four authorities against the published documents (ADR 0015 rule
1.5 and ADR 0042 rule 1.9):

- **Ranks.** `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview-rus.md` and `docs/project-overview.md` must state every
  ranked module exactly once in `R<n>` notation with its real rank from
  `cmake/layering.tsv`; an `L<n>` cell states that the rank table is the only
  numbering.
- **Generated facts regions.** `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview-rus.md`, `docs/project-overview.md` and `README.md`
  each contain exactly one `<!-- architecture-facts:begin -->` ..
  `<!-- architecture-facts:end -->` region with the canonical table computed
  from tracked files: `modules` (`cmake/layering.tsv`), `headers_total` /
  `headers_public` / `headers_detail` (`include/nexigen/` `.hpp`/`.h`, split by a
  `detail` path segment), `source_cpp` (`src/**/*.cpp`), `cli_tools`
  (`tools/nexigen-*` directories), `capabilities` / `requirements` /
  `scenarios` (`openspec/specs/**/spec.md` and `### Requirement` /
  `#### Scenario` lines), `adrs` (`docs/adr/*.md`) and `archived_changes`
  (directories under `openspec/changes/archive/`). A stale value fails with
  document, line, key and both values; missing, duplicated, nested or unbalanced
  markers fail separately. `python3 cmake/check_architecture_docs.py --root . --write`
  rewrites only existing regions and refuses a document without markers;
  `python3 cmake/check_architecture_docs.py --root . --show-facts` prints the
  computed table. Check mode never writes.
- **Module table metadata.** Where a table declares `Цель`/`Target`,
  `Тип`/`Type` or `Заголовки`/`Headers`, cells must match the primary target in
  `cmake/link-targets.tsv`, the `add_library(<target> <TYPE>)` declaration in
  `CMakeLists.txt`/`src/**/CMakeLists.txt` (excluding `ALIAS`), and the module's
  header count under `include/nexigen/<module>/` (detail included). Missing or
  ambiguous target/type fails; a rank-only layer table needs only ranks.
- **Diagram.** The `docs/architecture.md` mermaid map places every module under
  the subgraph naming its rank (only standalone `core` carries its rank in the
  label, `core · ранг 0`), and its module arrows (`-->`/`-.->`) must equal the
  direct module-to-module include edges computed from all headers under
  `include/nexigen/` (guarded optional headers included). A missing edge fails as
  `missing edge A -> B` and an extra edge as `extra edge A -> B`; the
  `tools/*` pseudo-node and its arrows are ignored.
- **Change facts.** Every active change carrying `expected-facts.tsv` must have
  its `before` value equal computed facts, and every archived change carrying
  `expected-facts.tsv` must match computed facts via `after` or a valid
  `amendment.md` (see Archive facts verification). Legacy archives without the
  file remain accepted, and `--write` refuses while any active or archived
  change-fact error exists.

`--self-test` covers the text-parser, facts-region and archived-change failure
modes; the synthetic tree scenarios in
`tests/quality/architecture_docs_gate_test.py` exercise stale, missing,
duplicated, nested and unbalanced regions, `--write` idempotence and refusal,
wrong/absent/ambiguous target and type, wrong header counts, missing and extra
diagram edges, tools arrows and all rank/placement regressions. It also covers
active and archived change facts, valid archived amendments and malformed
archived expected-facts files. `tests/quality/architecture_facts_integration_test.py`
verifies the entrypoints on a temporary copy of the tree: the shared runner
and the CTest gate command both fail on the same stale fact or stale archived
change (and pass after a valid amendment/reference), and `.githooks/pre-commit`
blocks a staged stale document. The gate runs in
`scripts/run-quality-gates.sh`, the hooks, `scripts/validate.sh` and as the
`nexigen_architecture_docs_gate` / `nexigen_architecture_docs_gate_selftest` /
`nexigen_architecture_facts_integration_test` CTest entries beside the layering
gate.

### Archive facts verification

Every active change MUST carry `expected-facts.tsv` in its change directory with
header `# fact<TAB>before<TAB>after` and one non-negative integer row for each
canonical fact key (`modules`, `headers_total`, `headers_public`,
`headers_detail`, `source_cpp`, `cli_tools`, `capabilities`, `requirements`,
`scenarios`, `adrs`, `archived_changes`). The normal architecture-docs check
(`python3 cmake/check_architecture_docs.py --root .`, invoked by
`scripts/run-quality-gates.sh`, the git hooks, CTest and `scripts/validate.sh`)
enforces this for every active change directory under `openspec/changes/<slug>`:
a missing or malformed file fails naming the full path
(`openspec/changes/<slug>/expected-facts.tsv`) and parser row or missing key;
a valid file whose `before` value differs from the computed fact fails naming
the change path, fact, expected `before` and actual value. The same gate also
validates every archived change under `openspec/changes/archive/<date>-<slug>`
that carries `expected-facts.tsv`: matching `after` values pass, a mismatch
passes only with a valid amendment (rules in item 3), and malformed archived
files fail closed naming the archive-relative path and row/missing key.
Archived legacy changes without the file remain accepted. `--write` refuses to
rewrite any fact region while any active or archived change-fact error exists.
`--check-change-facts <dir>` remains the read-only selected-change phase
comparator (active before/after or archived after/amendment verification) run
during close-out and is unchanged.

1. **Before completing close-out tasks or archiving:** run
   `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/<slug>`.
   It exits 0 only when computed facts match `before` and prints the expected
   `after` values (the state `--write` will produce after archive); a mismatch
   exits 1 naming the fact, expected `before` and actual value. Active changes
   never accept an amendment.
2. **After archive:** refresh the generated fact regions with
   `python3 cmake/check_architecture_docs.py --root . --write`, then run
   `python3 cmake/check_architecture_docs.py --root . --check-change-facts openspec/changes/archive/<date>-<slug>`.
   It exits 0 when computed facts match `after`; otherwise it exits 1 with each
   fact mismatch and any amendment errors. The same check runs for every
   archived change in the normal architecture-docs static gate after each
   archive.
3. **Mismatch and amendments:** an archived mismatch passes only when the
   archived change has a non-empty `amendment.md` containing a
   `Date: YYYY-MM-DD` line, a `Status:` line, a structured start-of-line fact
   entry `<fact>: <actual>` or `<fact> = <actual>` for every mismatched fact
   (optional `-`/`*` bullet and markdown backticks/bold; case-insensitive,
   underscores or spaces in the fact name; prose mentions and wrong values do
   not count), and an exact `amendment.md` filename/path reference token from
   at least one of `proposal.md`, `design.md` or `tasks.md` (a bare filename,
   relative or directory-prefixed path, or markdown link counts; substrings
   such as `old-amendment.md` or `amendment.md.bak` do not); the selected
   check then exits 0 reporting the amended keys and the normal static gate
   accepts the archive. Otherwise the check exits 1 naming every failed
   condition and the normal gate fails naming the archive path, mismatched
   fact and amendment reason. Missing/malformed `expected-facts.tsv`, invalid
   change paths and combining `--check-change-facts` with `--write` exit 2
   without writing; malformed archived files also fail the normal gate without
   writing.
4. **Post-archive spec restructures:** splitting, renaming or removing
   requirements or scenarios is a new change with its own spec delta. If such a
   restructure is folded into an archived change after the fact, the archived
   change MUST carry an append-only `amendment.md` recording the actual facts
   and the restructure, and every stale expected-fact line MUST be annotated
   with the actual value and a pointer to that amendment; never leave a stale
   expected number unqualified.
5. **Immutability:** archived delta specs and as-planned expectations stay
   historical; current `openspec/specs/` is authoritative for merged behavior.
6. **Archived task tails:** `openspec validate --archived` MUST stay green. An
   archived change whose remaining unchecked task is already complete or
   superseded is closed by marking that task `[x]` with a short evidence note
   (archive commit, follow-up change, or re-verified gate) appended to the task;
   never delete the task or leave the archive red.
7. **Successor archive check:** at each close-out/archive, run
   `python3 cmake/check_architecture_docs.py --root . --check-change-facts`
   on the immediately preceding archived change(s) whose `after` facts are
   affected by the new archive (at minimum the previous archive, plus any
   recent archive whose `scenarios`/`requirements`/`archived_changes`
   after-values moved). If drift exists, add an append-only `amendment.md` to
   the affected archive with `Date:`, `Status:`, structured `<fact>: <actual>`
   lines for every mismatched key, and an exact `amendment.md` reference from
   its `proposal.md`/`design.md`/`tasks.md`, all in the same commit as the new
   archive; verify both with `--check-change-facts`. The normal
   architecture-docs static gate (`scripts/run-quality-gates.sh`, hooks, CTest
   and `scripts/validate.sh`) now enforces every archived `expected-facts.tsv`
   and amendment, so successor amendments must be present in the same commit
   and a stale tail fails the gate instead of relying on discipline.

## Docs drift

```sh
python3 cmake/check_docs_links.py --root .
python3 cmake/check_docs_links.py --self-test
```

`cmake/check_docs_links.py` is the mechanical guard for the documentation sync.
It audits active prose documents (`README.md`, `TODO.md`, `GLOSSARY*.md`,
top-level `docs/*.md`, `docs/agents/*.md`, `docs/articles/**/*.md` and
`docs/safety/**/*.md`) for local
Markdown links, backticked path tokens and forbidden legacy identifiers, and
audits normative specifications (`openspec/specs/**/*.md`) for local Markdown
links and forbidden legacy identifiers. Backticked path tokens in normative
specifications are intentionally not resolved because specifications legitimately
quote retired or hypothetical paths and include-style header names. Closed `[x]`
`TODO.md` entries and the historical files named in
`cmake/docs-drift-allowlist.txt` are skipped. Local Markdown links are checked
outside fenced code blocks (relative to the document, with external schemes,
fragment-only anchors, globs and placeholders skipped); backticked
source/documentation path tokens with a documented extension and a `/` are
resolved against the repository root, `include/`, `include/nexigen/` and the
document directory (with placeholders, globs, URLs and external dependencies
skipped), and forbidden legacy identifiers come from the documentation-sync name
mapping. Findings print deterministically as `path:line: kind: detail`; a
non-allowlisted finding exits non-zero and a clean run prints the checked
document count.

The allowlist is one reviewed TSV file, `cmake/docs-drift-allowlist.txt`
(`kind<TAB>pattern<TAB>reason`), with narrow kinds for historical files,
runtime-generated artifacts, external dependencies, illustrative example paths
and contextual term exceptions (synchro runner terminology, canonical
execution-manager manifest keys and the illustrative `quality/docs-drift`
specification scenario naming forbidden tokens as examples). A missing or
malformed allowlist fails closed and names the path and row. The gate is
stdlib-only and read-only; it runs in `scripts/run-quality-gates.sh` (and
therefore the hooks, `scripts/validate.sh` and the CI static checks) and is
registered in CTest as `nexigen_docs_links_gate` and
`nexigen_docs_links_gate_selftest` with the Python-absent skip fallback. The
fixture scenarios live in `tests/quality/docs_drift_gate_test.py`.

### Word documentation exports

`scripts/regenerate-rus-docs.py` is the reproducible offline helper that
converts paired `docs/*-rus.md` sources to Word 97 `.doc` binaries. Its
`--self-test` check (rendering, pair discovery, command construction and OLE2
validation without LibreOffice) is registered in CTest as
`nexigen_regenerate_rus_docs_selftest` in the `quality` label, with the
Python-absent skip fallback.

The `docs/*-rus.doc` binaries are **not** regenerated by fast gates or CI, and
no gate invokes LibreOffice. After changing any `docs/*-rus.md`, run
`python3 scripts/regenerate-rus-docs.py` manually as a **release-checklist**
step, then commit the regenerated paired `docs/*-rus.doc` files. Missing
`soffice` fails with a diagnostic naming LibreOffice before modifying any
target; the `--self-test` CTest entry needs no LibreOffice.

## Detail privacy

```sh
python3 cmake/check_detail_privacy.py --root .
python3 cmake/check_detail_privacy.py --root . --report   # list every pair
```

A header under `include/nexigen/<module>/` that is not itself under a `detail/`
directory is public: it is installed and a consumer may include it. Such a
header may not include a header under a `detail/` directory of the **same**
module — `detail/` is private to the module and to the package, except for the
installed definitions-support rows declared once in
`cmake/definitions-support.tsv` (ADR 0051; currently ten rows: three `both`
and seven `com_only`, including the three COM-only synchro support headers from
ADR 0053, each with owner, ADR and reason). They are excluded from the
public `FILE_SET HEADERS`; `both` rows install in both COM modes and `com_only`
rows only with COM. The check prints one `file:line: from -> to` line per pair;
a cross-module `detail/` include remains the layering gate's rule and also
reads the same registry.

"Public" is the ownership map produced by `cmake/check_link_graph.py` when
`cmake/link-targets.tsv` and the module file sets are readable; a tree without
ownership falls back to the path rule (not under `detail/`).

Pre-existing pairs live in `cmake/detail-api-baseline.tsv`
(`public_header<TAB>detail_header<TAB>deadline<TAB>reason`, plus a
`# ceiling<TAB>N` comment). A new pair fails, a row whose include is gone fails
as stale (delete it), a row past its deadline fails, and a row beyond the
committed ceiling fails — so adding a violation back is rejected, not merely
reviewed, and the list only shrinks. The include scanner and the deadline rules
are shared with `cmake/check_layering.py`. The gate runs in
`scripts/run-quality-gates.sh` (and thus both hooks and `scripts/validate.sh`),
in CI next to the module-layering step, and as the
`nexigen_detail_privacy_gate` CTest entry, all with the same inputs;
`nexigen_detail_privacy_gate_selftest` covers the failure modes and the CTest
entry reports skipped when Python is unavailable.

Packaging smoke (`tests/packaging/smoke_test.sh`) parses
`cmake/definitions-support.tsv` with Bash/awk (no Python dependency) and checks
that exactly the rows allowed for the build's COM mode are installed; it fails
on any extra or missing `detail/` file. `tests/quality/install_surface_test.py`
loads the shared Python parser and asserts the installed set equals the public
ownership set plus the registry rows allowed for the COM build. The packaging
consumer `tests/packaging/consumer/metrics_meter.cpp` creates metrics through
the installed `metrics/detail/meter_impl.hpp` and runs in both COM modes.

Delete the module's rows when the last include goes. The install rule already
excludes `detail/` (change `module-surface`), except the
`cmake/definitions-support.tsv` rows (ADR 0051), so there is no per-module
switch to wait for. The decision record is
`docs/adr/0020-install-public-surface.md`.

## Link graph

```sh
python3 cmake/check_link_graph.py --root .
```

The include graph is the truth; this gate keeps the declared CMake link graph
in agreement with it. `cmake/link-targets.tsv` is the reviewed
`target<TAB>module<TAB>role` map for every `nexigen_*` library target
(`primary`, `secondary`, or `ignore` for infrastructure such as
`nexigen_options`). A `nexigen_*` target without a row, a row whose target
CMake no longer declares, and a row naming an unknown module each fail.

For every module M the gate evaluates three rules:

- **include without link** -- every module a file of M includes must be
  reachable through declared links. An include from `include/` needs a
  propagating (`PUBLIC`/`INTERFACE`) edge; an include from `src/` accepts any
  edge. Reachability starts from all of M's targets (secondaries such as
  `nexigen_logging_com` included) and continues through the primary target of
  another module and its same-module sub-area chain (for example an INTERFACE
  umbrella such as `nexigen_exec` reaching its exported
  `exec_manifest`/`exec_state_control`/`exec_supervision` sub-targets).
- **link against rank** -- a declared edge between two modules must point
  strictly downward in `cmake/layering.tsv`; third-party links
  (`Threads::Threads`, `iceoryx2-cxx::...`) are ignored.
- **link without include** -- a direct module-to-module link that no include of
  the linking module justifies is reported. Transitive necessity is not
  modelled; a link that a final link step actually needs is kept and
  baselined with a reason.

Pre-existing mismatches live in `cmake/link-graph-baseline.tsv`
(`module<TAB>dependency<TAB>rule<TAB>kind<TAB>count<TAB>deadline<TAB>reason`).
`kind` is `hdr`, `src` or `-`; `count` is the include-line ceiling for
`include-without-link` and `1` for the link rules. A new mismatch fails, a row
whose mismatch is gone fails as stale (delete it), a count above or below the
recorded value fails (lower the row), and a row past its deadline fails. Rows
may only be added or raised at the gate's introduction, never afterwards.

**Ownership closes the module-level blind spot.** Every header under
`include/nexigen/` is listed by exactly one target in a `FILE_SET HEADERS` (or
is an internal source of that target for `detail/`). An include in a header is
resolved against the owning target's links: a public file set requires a
propagating (`PUBLIC`/`INTERFACE`) link, an internal header accepts any
visibility, and a sibling target of the same module cannot satisfy it unless
the owning target links that sibling (a downward same-module sub-area include
passes; an upward or missing link fails as include without link with the owning
target named). The same-module target graph must be acyclic; an INTERFACE
umbrella propagates through its exported sub-area targets. All sub-area targets
have `secondary` rows in `cmake/link-targets.tsv`, carry `EXPORT_NAME` export
properties and install from their public file sets. An unowned, doubly-owned,
wrong-module header, a target cycle, or a `${...}`/`$<...>` entry in `FILES`
fails the gate. Includes from `src/`, `tools/`, `tests/` and `examples/` keep
module granularity. The ownership map is emitted as JSON with `--json` for
`install-public-surface` and other readers. See ADR 0019 and ADR 0046.

The gate parses `target_link_libraries` statically (multi-line calls, comments,
the union of `if()` branches) so it needs no configured tree and runs in the
hooks. It fails loudly when a `nexigen_` target appears inside a variable or
generator expression it cannot read. The gate runs in
`scripts/run-quality-gates.sh` (and thus both hooks and `scripts/validate.sh`),
in `scripts/validate.sh`, in CI next to the layering step, and as the
`nexigen_link_graph_gate` CTest entry, all with the same inputs. The self-test
is `nexigen_link_graph_gate_selftest`. When Python is unavailable the CTest
entry reports skipped instead of passing. The decision record is
`docs/adr/0017-link-graph-gate.md`.

## JSON-free headers

```sh
python3 cmake/check_json_free.py --root .
```

`cmake/json-free-headers.txt` lists headers, relative to `include/nexigen/`,
whose transitive project-include closure must never reach the full
`nlohmann/json.hpp` parser. A forward declaration (`nlohmann/json_fwd.hpp`) is
allowed: it is cheap and is how a compiled vocabulary pair is declared
(ADR 0031). Names include the JSON-free vocabulary (`core/error_code.hpp`,
`core/enum_engine.hpp`), the two core vocabulary headers whose JSON pair is
compiled (`core/result.hpp`, `core/log_level.hpp`), the hot-path core headers
(`spsc_ring_buffer`, `shard_pool`, `thread_management`, `affinity`) and every
header the migration proved parser-free. A listed header that reaches the
parser fails with the shortest include chain; a listed path that no longer
exists fails as stale (drop the line); a new header joins the list once it
proves it never reaches the parser (a direct `nlohmann/json_fwd.hpp` include is
acceptable when the pair is defined in a compiled unit).

Membership is the contract, not a directory rule: most headers legitimately
define a per-type JSON pair by mandate. To add a header, rewrite its carrier
include from `result.hpp` to `error_code.hpp` (and `enum_traits.hpp` to
`enum_engine.hpp`), or move the pair's definition to `src/<module>/` and declare
it with `json_fwd`, build all trees, then add its line. A converted header joins
the list only when its *whole* project closure is parser-free; a header that
still reaches `app/supervision_settings.hpp`, `core/settings_io.hpp` or another
keeper joins only with the optional parser program (wave 4 in ADR 0035). The
gate runs in `scripts/run-quality-gates.sh`, CI next to the layering step, and
as the `nexigen_json_free_gate` CTest entry; `nexigen_json_free_gate_selftest`
covers the failure modes. The decision records are
`docs/adr/0016-json-free-vocabulary.md`, `docs/adr/0031-json-out-of-line-core.md`,
`docs/adr/0032-json-out-of-line-modules.md`,
`docs/adr/0033-json-out-of-line-wave-2.md` and
`docs/adr/0034-json-out-of-line-wave-3.md`. Wave 4 is
`docs/adr/0035-json-out-of-line-wave-4.md`. Compile-surface wave 3
(ADR 0059) adds the 35 newly parser-free public headers (3 `app`, 2
`exec/control` metrics, 1 `logging`, 17 `metrics`, 12 `tracing`) for 242 total
entries: inline diagnostic `to_json` templates and helpers now include only
`nlohmann/json_fwd.hpp` and delegate construction to compiled non-template
helpers in the owning module's existing unit (`snapshot_format.cpp`,
`vocabulary_json.cpp`, `record_format.cpp`, `supervision_settings.cpp`), with
no added public header. The gate runs in `scripts/run-quality-gates.sh`, CI and
`nexigen_json_free_gate`; `nexigen_json_free_gate_selftest` covers its failure
modes.

## com vocabulary/transport split

```sh
python3 cmake/check_com_dependencies.py --root .
```

`cmake/com-groups.tsv` classifies every header under `include/nexigen/com/`
as `vocabulary` or `transport`, relative to `include/nexigen/`. A vocabulary
header must not reach `iox2/iceoryx2.hpp` or `nlohmann/json.hpp` through its
project closure; the check prints the shortest chain. An unlisted header, a
listed header that no longer exists, and an unknown group all fail.

`cmake/com-vocabulary-baseline.tsv` is the dated allowance for the headers that
still carried a heavy include during the migration
(`header<TAB>include<TAB>deadline<TAB>reason`, plus a `# ceiling`). A row is
keyed by the header that includes the heavy header directly, so a vocabulary
header that reaches JSON through a baselined vocabulary header is allowed; a
row whose include is gone fails as stale, and a row past its deadline fails.
The baseline is empty (`ceiling 0`) now that the migration closed. The gate runs
in `scripts/run-quality-gates.sh`, CI, and as the
`nexigen_com_dependencies_gate` CTest entry;
`nexigen_com_dependencies_gate_selftest` covers the failure modes (unlisted
header, transport include, chain through a transport header, stale/expired/
over-ceiling baseline). The decision record is
`docs/adr/0025-com-compiled-units.md`.

## Header closure budget

```sh
python3 cmake/check_header_closure.py --root . --report
```

`cmake/header-closure-budget.tsv` lists public facades, relative to
`include/nexigen/`, and the maximum number of other project headers their
transitive `#include` closure may reach. The header itself is not counted. The
public-facade rows are `app/application.hpp` ≤ 50 (measured 38 after
`shrink-module-namespace-exceptions`, ADR 0075) and
`app/telemetry_core.hpp` ≤ 15 (measured 7 after the declaration/definitions
split, down from 125; ADR 0046), `metrics/meter.hpp` (measured 11, target ≤ 20;
pre-split 35), `metrics/metric_provider.hpp` (measured 20, target ≤ 30;
pre-split 48), `metrics/detail/meter_impl.hpp` (measured 35, target ≤ 60), and
the six `app/detail/` definitions-support headers including
`application_impl_state.hpp` (measured 53 after ADR 0077, carrying
`ApplicationImpl<Policy>`, `ApplicationImplState<Policy>` and
`ApplicationSupervision`), `application_impl_definitions.hpp` (lowered
180 → 149 → 148 → 129 → 98 → 102 → 99), `application_instruments_definitions.hpp`
(measured 76, budget lowered 92 → 76), `telemetry_core_impl.hpp` (measured 74,
target ≤ 105), `application_impl_state.hpp` (55 → 53 after ADR 0077, up from 36
after wave 5, down from 47) and `metrics/detail/meter_impl.hpp` (measured 34,
target ≤ 60); the former separate application declaration and supervision rows were merged
into `app/detail/application_impl_state.hpp` by ADR 0077. The synchro
declaration surfaces `synchro/sync_generator.hpp` / `sync_consumer.hpp` /
`sync_runner.hpp` (measured 38/42/44 after ADR 0075, up from 28/34/36, budget
≤ 50 each; pre-split 102/91/98) and their COM-only installed support headers
`synchro/detail/sync_generator_impl.hpp` (86 after ADR 0077, down from 88),
`sync_consumer_impl.hpp` (75, down from 77)
and `sync_runner_impl.hpp` (84, down from 86) were added by
ADR 0053 and lowered by compile-surface waves 4 and 5; ADR 0075 updated the
six affected dependent rows to their measured values without adding a row or
raising a public facade budget, and ADR 0077 removed the two deleted support
rows (42 → 40 closure rows). Compile-surface wave 6 (ADR 0079) adds measured
rows for `hw/can/com/can_receiver.hpp` and `hw/can/com/can_transmitter.hpp`
(43 each after the compiled `Impl` split; pre-wave 55/53), taking the registry
to 42 rows. Compile-surface wave 3
(ADR 0059) adds measured rows for `metrics/metric_record.hpp` (13),
`metrics/metric_snapshot.hpp` (17), `metrics/instrument_helpers.hpp` (18),
`tracing/span_record.hpp` (9), `tracing/tracer.hpp` (15),
`tracing/scoped_span.hpp` (13), `tracing/composite_trace_sink.hpp` (15) and
`exec/instance/detail/instance_stop.hpp` (7, down from 14). Compile-surface
wave 4 (ADR 0062) lowers `app/detail/application_impl_definitions.hpp`
148 → 129 and `app/detail/telemetry_core_impl.hpp` 94 → 90 and adds measured
rows for `app/detail/application_impl_state.hpp` (47, down from 64),
the later-merged application supervision row (13, down from 40),
`exec/control/detail/execution_time_monitor.hpp` (17 after wave 5, down from 43)
and `exec/suite/detail/suite_runtime_state.hpp` (20 after wave 5, down from 46).
Compile-surface wave 5 (ADR 0065) lowers those rows to their measured values
and lowers `telemetry_core_impl.hpp` 90 → 74, `application_impl_definitions.hpp`
129 → 98, `application_impl_state.hpp` 47 → 36, synchro supports 97/86/94 →
87/76/85, `execution_time_monitor.hpp` 43 → 17 and `suite_runtime_state.hpp`
46 → 20. ADR 0050 records the
metrics declaration split and the settings/application include trims. The
tool-only `CanClient` header left the installed library surface for
`tools/can-support` and has no row (ADR 0044). A row whose closure grows fails;
a row naming a missing header fails as stale. Raising a row is a reviewed edit
with a reason, like the ratchet. The gate runs in
`scripts/run-quality-gates.sh`, CI next to the JSON-free step, and as the
`nexigen_header_closure_gate` CTest entry;
`nexigen_header_closure_gate_selftest` covers the failure modes. The decision
record is `docs/adr/0018-application-compile-surface.md` (extended by ADR 0046
and ADR 0050).

## Header prints

```sh
python3 cmake/check_header_prints.py --root .
```

Headers under `include/nexigen/` must not call `fprintf`, `printf`, `puts` or
`std::cerr`; cold-path failures return diagnostics and the CLI prints them. A
header must also never include a `.cpp`, `.cc` or `.c` file: template
definitions a consumer must see are delivered as a definitions-support header
(installed, but outside the public set), not as a source inside a header. The
gate runs in `scripts/run-quality-gates.sh`, CI and as the
`nexigen_header_prints_gate` CTest entry; `nexigen_header_prints_gate_selftest`
covers the failure modes for both rules. The decision records are ADR 0018
(print rule) and ADR 0022 (source-include rule).

## Module namespace

```sh
python3 cmake/check_module_namespace.py --root .
```

Every top-level namespace block opened by a header under
`include/nexigen/<module>/` must be `nexigen::<module>` or a sub-namespace of
it. `std` blocks (the mandated `std::formatter` specialisations) are allowed by
construction, and a `nexigen::core` block is allowed only when it contains
nothing but `EnumTraits` specialisations. A header that opens any other
namespace needs a row in
`cmake/module-namespace-exceptions.tsv` (`header<TAB>namespace<TAB>reason`); the
file is shrink-only, so a stale row fails. The gate runs in
`scripts/run-quality-gates.sh`, CI and as the `nexigen_module_namespace_gate`
CTest entry; `nexigen_module_namespace_gate_selftest` covers the wrong
namespace, the allowed blocks, a listed exception and a stale row. It reports
`Skipped` when Python is unavailable. The decision record is ADR 0026.

`shrink-module-namespace-exceptions` (ADR 0075) shrank the exception file
25 → 11 rows by replacing 14 cross-module namespace blocks with existing
owning-module headers (`app/application.hpp` metrics/tracing;
`app/application_ports.hpp` com; `app/telemetry_layout.hpp` metrics/tracing;
`canopen/observability/detail/runtime_metrics.hpp` metrics; synchro
consumer/generator/runner com/metrics; `hw/can/com` receiver/transmitter com).
`com/pubsub/node.hpp` now carries the module-local
`com::EventConsumerSet` forward declaration so `sync_runner.hpp` keeps its
`wait_set()` signatures without opening `nexigen::com`. The 11 remaining rows
are the deliberate cases: `app/application.hpp` com; `app/telemetry_identity.hpp`
logging/metrics/tracing; `app/app_settings.hpp` tracing; `app/telemetry_core.hpp`
chrono/logging/metrics/tracing; `core/serialization_mandate.hpp` `nexigen`;
and `metrics/metric_provider.hpp` runtime. The gate reports
`ok (11 exception(s))`.

## Viewer duplication

```sh
python3 cmake/check_viewer_duplication.py --root .
python3 cmake/check_viewer_duplication.py --self-test
```

`tools/viewer-common/` owns the code the desktop viewers share
(`nexigen_viewer_common` for GUI-free state, including the `PaneSpec` pane
descriptor and `process_cpu_ns()` process CPU-time helper, and
`nexigen_viewer_common_ui` for the theme and splash under the GUI gate). Every
viewer keeps its own fixed pane table and headless golden pane-list test. A
viewer that carries a file the layer owns has re-forked it: the gate compares each `tools/nexigen-<viewer>/` file by
basename with the shared payload under `include/nexigen/viewer/` and `src/`
(so `ui/theme.cpp` finds `src/theme.cpp`), and by exact relative path for
everything else (the per-viewer `CMakeLists.txt`). A pair is allowed only with a
reason in `cmake/viewer-duplication-exceptions.tsv`
(`viewer<TAB>path<TAB>reason`); the file is shrink-only, so a stale row fails. A
viewer reference to a `nexigen/viewer/<file>` header the layer no longer ships
also fails. The gate runs in `scripts/run-quality-gates.sh`, CI and as the
`nexigen_viewer_duplication_gate` CTest entry;
`nexigen_viewer_duplication_gate_selftest` covers the copy, the recorded
exception, the missing reason, the stale row, the unknown viewer and the missing
shared header. It reports `Skipped` when Python is unavailable. The decision
record is ADR 0027.

## Public surface

```sh
python3 cmake/check_public_surface.py --root .
python3 cmake/check_public_surface.py --root . --report   # classification
```
A public-path header whose declarations live in a `detail` namespace is a
promoted helper. It stays installed only when one of its declared names appears
in another public header, or when it has a row in `cmake/public-surface.tsv`
(`header<TAB>module<TAB>reason<TAB>deadline`). Rows are shrink-only: a row whose header is
no longer public, or whose deadline passed, fails. Headers that declare in the
module's public namespace are API by construction and need no row. The current registry holds 13 rows for 556 public headers (ADR 0077). The gate runs
in `scripts/run-quality-gates.sh`, CI and as the `nexigen_public_surface_gate`
CTest entry; `nexigen_public_surface_gate_selftest` covers the unlisted, expired,
stale signature-backed and module-mismatch cases. The decision record is ADR 0023.

`nexigen_configure_equivalence` compares a configured tree's library targets
with `tests/quality/fixtures/configure-baseline-com.tsv` or
`configure-baseline-nocom.tsv`. Every module target's sources, include
directories, definitions, options, links and PCH must match. The comparison is
configuration independent where it must be: optional viewer targets and the
global `nexigen_options` compile options (compiler warning set, sanitizers, LTO)
are ignored because they legitimately differ per tree, and build-tree dependency
paths are normalised to `${BUILD}`. The fixture is per COM setting; configuring
a canonical COM or COM-off tree regenerates it. Because `nexigen_options`
compile options are ignored here, the RTTI mode is verified separately:
`nexigen_rtti_gate` (`cmake/check_rtti_policy.py --compile-commands`) requires
every project compile command to carry `-frtti` for COM ON or `-fno-rtti` for
COM OFF in both configured trees, with no extra ignored baseline rows.

## Change-cycle (inner) loop

Use targeted commands per edit; the heavy tiers below are milestones/CI only
and never run concurrently (AGENTS.md). Run `clang-format -i` on every changed
C++ file immediately after the edit, before any build or test:

```sh
clang-format -i <changed files>
cmake --build build-verify --target nexigen_<module>_tests -j 64
ctest --test-dir build-verify -j 64 -R '^nexigen_<module>_tests$' --output-on-failure
# or run the test binary directly:
./build-verify/tests/nexigen_<module>_tests
```

`scripts/validate.sh --tier module --modules <m1,m2>` is the pre-commit
wrapper: it runs the static gates (~5–7 s), then the affected module targets
and CTest. Every tier runs static gates and `clang-format --dry-run --Werror`
over the working set first and fails fast (`VALIDATION RED` before any build
or test) when one of them fails, so a formatting or gate error never pays for
a heavy build, coverage or matrix run. `tests/quality/validate_script_test.py`
locks this fail-fast contract along with the tier ordering. The shared static gate ladder (`scripts/run-quality-gates.sh`, also
`pre-commit`/`pre-push`) takes ~3.1 s with bounded parallelism (default
`min(4, CPU count)`, `NEXIGEN_GATE_JOBS=1` for serial behaviour); it runs
`check_architecture_docs` and `check_test_scheduling` first, reports output in
fixed manifest order and lets the first failing gate in manifest order decide
the verdict (ADR 0080).

Schedule properties express intent through `cmake/TestScheduling.cmake`:
`nexigen_test_mutual_exclusion(...)` sets `RESOURCE_LOCK
"nexigen-heavy-com"` only and lets heavy e2e/example tests overlap unrelated
tests, while `nexigen_test_exclusive(...)` adds `RUN_SERIAL TRUE` and is
reserved for the nine timing/latency/affinity tests in
`quality/run-serial-allowlist.tsv` (enforced by `check_test_scheduling.py`;
raw `RUN_SERIAL` outside the helper fails). `--tier ci` runs the static gates,
Debug build+CTest and the existing Release/ASan/TSan trees sequentially
(~4.6 min measured; no clang-tidy). Run `--tier tidy`, the coverage tiers
(~3.5/6 min steps) or the full eight-cell matrix (~15 min measured, budget rows
in `quality/test-cycle-budget.tsv`) only at milestones; measured changes are
recorded in ADR 0080.

## Hooks

- `pre-commit` — `clang-format --dry-run --Werror` over the staged C++ files,
  then the static gates over the whole tree.
- `pre-push` — the same static gates over the whole tree (no build, no
  formatter).

The hooks and `scripts/validate.sh` share the same runner:
`scripts/run-quality-gates.sh`; the runner delegates the independent gates to
the bounded-parallel, deterministic-output `cmake/quality_gate_runner.py`
(28 checks, `check_architecture_docs` and `check_test_scheduling` first,
ADR 0080).

## Heavy tiers

These tiers are optional locally and run in CI nightly or on a separate job.
Every one of them is documented so the local command reproduces the CI verdict.

### Full test matrix

```sh
scripts/run-test-matrix.sh -j 64
```

`quality/test-matrix.tsv` is the canonical eight-cell manifest:
`debug-{nocom,com}` (Debug + `NEXIGEN_ENABLE_FAULT_INJECTION=ON`),
`release-{nocom,com}` (Release + `NEXIGEN_NATIVE_ARCH=ON` +
`NEXIGEN_STRICT_LATENCY_TESTS=ON`; LTO from `Optimizations.cmake`),
`tsan-{nocom,com}` (`RelWithDebInfo` + `NEXIGEN_ENABLE_TSAN=ON`) and
`asan-{nocom,com}` (Debug + `NEXIGEN_ENABLE_ASAN=ON` with
`ASAN_OPTIONS=detect_leaks=1:abort_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1:print_summary=1`). Each pair
runs once with `NEXIGEN_ENABLE_COM=OFF` and once with `ON`.

The runner configures a dedicated tree under `build-matrix/<config>`, builds it
with `-j 64`, and runs the full registered CTest suite with
`-j 64 --output-on-failure`, strictly one cell at a time and never in the
background. Logs are `<build-tree>/matrix-{configure,build,ctest}.log`; the
per-cell verdict TSV is written to `build-matrix/test-matrix-summary.tsv` and
printed at the end. Default fail-fast stops at the first failing cell and leaves
later cells `NOT RUN`; `--keep-going` runs every cell and still exits non-zero if
any fails. A cell passes only on exit 0 with a parsed CTest summary showing
`0 tests failed out of N` and `N > 0`; a missing summary, zero-test run, failed
step or missing manifest cell is red and names the cell. `--list` prints the
rows, `--dry-run` prints all commands without executing or creating files, and
`--self-test` covers manifest validation. `NEXIGEN_ICEORYX2_SOURCE_DIR` is
forwarded to COM cells as `-DFETCHCONTENT_SOURCE_DIR_ICEORYX2`.

This is the local authoritative 2x4 Debug/Release/TSan/ASan x
COM/COM-free matrix; `scripts/validate.sh --tier ci` stays the faster outer loop
(static gates, Debug plus the existing configured trees, all sequential;
clang-tidy analysis is the separate `--tier tidy` entrypoint, not part of the
ci tier — ADR 0080). `tests/quality/validate_script_test.py` locks the
`validate.sh` contract down with stub `cmake`/`ctest`: sequential fixed-order
execution, default `-j 64` propagation, ci-tier analyzer compatibility,
fail-fast on static-gate/format errors before any build, and a missing
configured tree failing red by name. `build-matrix/` is ignored by the
`build-*/` rule and kept by `scripts/clean.sh`.

**Report-only wall-time budgets.** `quality/test-cycle-budget.tsv` records a
planning ceiling for the eight matrix cells and the two coverage tiers with
the strict grammar `# scope<TAB>budget_s<TAB>target_date<TAB>adr` (positive
integer seconds, ISO date or `-`, existing `docs/adr/` file or `-`; ADR 0068).
Compare the latest measurements with:

```sh
python3 cmake/report_test_cycle.py --root .
python3 cmake/report_test_cycle.py --self-test
```

The helper reads `build-matrix/test-matrix-summary.tsv` (`config`/`wall_s`)
and the coverage logs' last `Total Test time (real) = N sec`, prints
`scope<TAB>measured_s<TAB>budget_s<TAB>status` (`within`, `OVER`, `SKIP`),
prints `unknown`/`SKIP` for missing observations, and prints a report-only
warning for an `OVER` while still exiting `0`. It exits `2` only on malformed
budget/usage (`--budget`, `--matrix-summary`, `--coverage-log`,
`--coverage-com-log` override the defaults). `nexigen_test_cycle_report_selftest`
runs the compiler-free self-test in CTest. **No timing gate:** the helper is
never wired into `scripts/run-quality-gates.sh`, `release_bar.py`, the matrix
runner's exit status or any failing gate, and an overrun never fails a cell,
tier, gate or release bar. Current ceilings (planning references only, tightened
from the ADR 0080 remeasure):

| Scope | Budget (s) |
|---|---:|
| `debug-nocom` | 68 |
| `debug-com` | 166 |
| `release-nocom` | 67 |
| `release-com` | 163 |
| `tsan-nocom` | 98 |
| `tsan-com` | 203 |
| `asan-nocom` | 80 |
| `asan-com` | 195 |
| `coverage` | 208 |
| `coverage-com` | 327 |

### Sanitizers

```sh
scripts/validate.sh --tier sanitize --j 64
```

Configures `build-sanitize` with `-DNEXIGEN_ENABLE_ASAN=ON` (the target links
`-fsanitize=address,undefined`), builds the full tree, and runs the whole suite
with `ASAN_OPTIONS=detect_leaks=1:abort_on_error=1` and
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`. The CI `ASan+UBSan` matrix
entry runs the same configuration and environment. No extra tooling is needed.

### clang-tidy

```sh
# pinned analyzer (x86_64-linux wheel; see cmake/tidy-toolchain.txt)
python3 -m venv .venv-tidy
.venv-tidy/bin/pip install clang-tidy==19.1.0.1

scripts/validate.sh --tier tidy --j 64
# or point the tier at an already installed binary
NEXIGEN_CLANG_TIDY=.venv-tidy/bin/clang-tidy scripts/validate.sh --tier tidy --j 64
```

Configures `build-tidy` with Clang and `-DNEXIGEN_ENABLE_COM=ON`, builds the
tree (tests and tools included so their headers are instantiated), and runs
`cmake/check_tidy.py --scope all` over every `src/`, `tests/` and `tools/`
translation unit. The script uses the compilation database, so `include/`
findings surface through the TUs that include them.

`--tier tidy` is the sole local analyzer entrypoint; `--tier ci` deliberately
does not invoke clang-tidy against the GCC build tree (ADR 0080).

**The analyzer is pinned.** `cmake/tidy-toolchain.txt` records the package, the
version to install and the expected `--version` string. The gate fails *before
analyzing* when the running `clang-tidy` reports a different version, names both
versions and prints the install command above. CI installs the same wheel into
`$RUNNER_TEMP/tidy-venv`; `scripts/validate.sh` forwards `NEXIGEN_CLANG_TIDY`
when it is set and otherwise uses the `PATH` binary, which the version check then
policies.

**Precompiled headers are parsed from source.** A PCH records the branch of the
compiler that built it, so a distro-built PCH is unreadable by the vanilla wheel
even at the same LLVM version. The gate copies the compilation database to a
temporary directory, drops `-include-pch`, keeps CMake's
`-include <cmake_pch.hxx>` and prints `parsed N precompiled header(s) from
source`. The preprocessed input is unchanged; the analysis no longer depends on
the compiler that built the tree (ADR 0041, D6).

**The baseline is counted and shrink-only.** `cmake/tidy-baseline.tsv` has one
row per `(path, check)`:

```
# path	check	count	deadline	reason
include/nexigen/app/detail/telemetry_core_impl.hpp	bugprone-unchecked-optional-access	7	2027-03-31	bugprone-review; ADR 0041
```

`count` is the number of distinct `(path, line, check)` sites in that file, a
header finding reported by many TUs counting once. The gate fails on a finding
beyond the accepted count (new finding), on fewer findings than accepted (stale
row), on a row with no finding at all (delete the row) and on an expired
deadline. A line shift therefore changes nothing; only a change in the finding
count does. The reason is the check family (`analyzer`, `bugprone`,
`performance`, `security`, `other`) plus the review rule and ADR 0041.
After `quick-hygiene-closeout` the baseline was **143 rows / 450 findings** (was
164 rows / 480 findings): the five correctness/performance families
(`bugprone-use-after-move`, `bugprone-suspicious-stringview-data-usage`,
`bugprone-integer-division`, `performance-move-const-arg`,
`bugprone-suspicious-memory-comparison`) were fixed without suppressions (all
70 findings removed). The refresh also reconciled pre-existing renamed split
files in the baseline, hence the honest residual was 143/450 rather than
133/410.

After `tidy-critical-burndown` the baseline is **80 rows / 245 findings**
(143/450 → 80/245): the 62 selected rows / 203 findings in five families were
fixed without suppressions — production `bugprone-unchecked-optional-access`
(22 rows / 68 findings), production
`bugprone-implicit-widening-of-multiplication-result` (6/6),
`clang-analyzer-optin.core.EnumCastOutOfRange` (24/66),
`clang-analyzer-cplusplus.NewDeleteLeaks` (5/45) and
`clang-analyzer-unix.StdCLibraryFunctions` (5/18). The return-value guards also
cleared one incidental unselected row (`tests/core/core_test.cpp`
`clang-analyzer-core.NonNullParamChecker`, 2 findings), and nine post-baseline
findings already present on the clean tree before the change were reconciled
without adding new rows, so the regenerated baseline is shrink-only. The
unselected residual is **80 rows / 245 findings**; the deadline
(`2027-03-31`), analyzer pin, checks, scope and ADR 0041 policy are unchanged.

Two deviations from the original change plan are accepted and recorded here:
the projected **81 rows / 247 findings** and 60-file scope became **80 rows /
245 findings** and **63 source/test/CMake files** because the incidental
`NonNullParamChecker` row and nine pre-baseline findings were cleared and the
fix required `tests/app/app_test_support.hpp` (test-factory ownership),
`tests/com/com_failures_test.cpp` (test optional guard) and
`tests/CMakeLists.txt` (`nexigen_phm` link for `suite_control_test`). The
`EnumCastOutOfRange` test fixes use `std::bit_cast` from the enum's underlying
integer type as the accepted underlying-integer path for out-of-range
rendering/validation assertions; no out-of-range `static_cast` to an enum
remains.

Regeneration is explicit and prints what it wrote:

```sh
python3 cmake/check_tidy.py --build-dir build-tidy --scope all \
    --clang-tidy .venv-tidy/bin/clang-tidy --write-baseline
```

The gate's own rules are tested without a compiler or build tree:
`cmake/check_tidy.py --self-test` covers the toolchain, grammar, matching,
families, PCH and write paths, and `tests/quality/tidy_gate_test.py` drives the
whole gate with a stub analyzer. Both run in CTest, and the tidy job and
`scripts/validate.sh --tier tidy` run the self-test before the real analysis.

Prerequisites: `clang++`, the pinned `clang-tidy` (or a matching package whose
`--version` equals the pin), `cargo`.

### Build budget

```sh
python3 cmake/check_build_budget.py --root .
python3 cmake/measure_build_budget.py --build-dir build-tidy --samples 5 --warmup 1
```

The incremental measurement discards `--warmup` compiles (default one) per
available fixed sample translation unit, then runs the `--samples` measured
rounds (default five) in rotated interleaved TU order and reads each
`ExecuteCompiler` duration from Clang's `-ftime-trace`. stdout prints each TU's
sample count, median and `spread_pct`, and only the report-only
`incremental_p95_ms` row (aggregate p95 over all measured durations) is replaced
in the five-column `quality/build-budget.tsv`; every other row, comment and
order stays byte-identical. The current recorded value is **669.3 ms**
(2026-12-22, Clang 21.1.8 `build-tidy`, five present fixed sample TUs, 1
warmup + 5 measured rounds = 30 compiles / 25 measured durations; previous
values 727.0 ms with two absent sample paths, 740.9 ms and 1 523.9 ms).
Per-TU medians/spreads in the committed run: `exec/control/execution_dependency`
364.3 ms / 1.0 %, `chrono/adjtimex_status` 651.6 ms / 3.4 %,
`core/log_level_json` 162.2 ms / 3.6 %, `metrics/prometheus_render` 95.8 ms /
3.4 %, `hub/discovery` 667.0 ms / 1.9 %. The repaired fixed sample paths are
`src/exec/control/execution_dependency.cpp`, `src/chrono/adjtimex_status.cpp`,
`src/core/log_level_json.cpp`, `src/metrics/prometheus_render.cpp` and
`src/hub/discovery.cpp`; all five are present in `build-tidy` with no
missing-path warnings. There is no gate, ceiling or spread threshold.
`cmake/measure_build_budget.py --self-test` is compiler-free and CTest
registers it as `nexigen_measure_build_budget_selftest`; the compiler-free
`nexigen_measurement_calibration_test` (`tests/quality/measurement_calibration_test.py`,
ADR 0078) checks that the five sample paths exist and are unique.

`quality/build-budget.tsv` is the authority for the current build-budget rows:
five enforced shrink-only rows (`public_headers`, `header_ratio`,
`json_reach_share`, `json_direct_carriers`, `header_closure_over_50`) plus the
report-only `incremental_p95_ms` row. The gate prints the current measured
values and compares them with the recorded ceiling: a value above the ceiling
fails now, and a value below it fails until the ceiling is lowered in the same
change; a row with a target date fails after that date while missing its target.
Current recorded measurements are `public_headers` 556, `header_ratio` ceiling
1.394 (measured 1.393 = 556 headers / 399 `.cpp`), `json_reach_share` 1.8 %
(10 / 556) with 1.8 % target, `json_direct_carriers` 8 with 8 target, and
`header_closure_over_50` 2 with ceiling 2 and target 2, no date (lowered
4 → 2 by ADR 0079 after the CAN bridge declaration-surface split; history:
raised 2 → 4 by ADR 0075 after the shrink-module-namespace-exceptions header
includes and lowered 3 → 2 by ADR 0065). `public_headers` lowered
567 → 556 and `header_ratio` lowered 1.422 → 1.394 by ADR 0077.

- **Fan-in** (not a row): a public header under `include/nexigen/` may be included
  by at most 150 maintained files. `quality/foundational-headers.txt` exempts at
  most eight ubiquitous headers, each with a written reason (`core/result.hpp` is
  the only entry). Adding an exemption requires review and a reason; the cap is
  part of the gate.
- **`public_headers`**: installed public headers, non-`detail/`. Today 556.
- **`header_ratio`**: public non-`detail/`, non-shim headers divided by `src/` +
  `tools/` translation units. It is a **reference** metric with no dated target:
  reuse work raises it while improving the tree, and an empty `.cpp` lowers it
  without changing the code. The ceiling still catches a sudden surface jump.
  Current ceiling 1.394, measured 1.393 (556 headers / 399 cpp); the ceiling
  moved 1.481 -> 1.485 in `formalize-com-rtti` after deleting the obsolete
  `tools/nexigen-canview/model/rtti_anchor.cpp`, lowered 1.485 → 1.477 by
  `hub-http-server-decompose` (ADR 0052), lowered 1.477 → 1.454 by
  `canview-window-decompose` (ADR 0054) when six private UI translation units
  joined `tools/`, lowered 1.454 → 1.436 by `logview-window-decompose`
  (ADR 0055) when five private UI translation units joined `tools/`, and
  lowered 1.436 → 1.422 by `viewer-ui-convergence` (ADR 0056) when the canview
  and logview pane tables and golden pane-list tests joined `tools/`, and
  lowered 1.422 → 1.394 by `public-surface-and-definitions-shrink` (ADR 0077)
  when 11 public headers were demoted, merged or deleted; that history is
  governed by ADR 0049.
- **`json_reach_share`**: the percentage of public non-`detail/`, non-shim
  headers whose transitive project-include closure reaches the full
  `nlohmann/json.hpp` parser. Reaching only `nlohmann/json_fwd.hpp` does not
  count; the forward declaration is cheap. Today 1.8 % (10 / 556), with the
  1.8 % target met and no target date (ADR 0032, re-measured in ADR 0046,
  lowered 9.3 → 8.5 % by ADR 0050 after the metrics declaration split,
  8.5 → 7.9 % by ADR 0053 after the synchro declaration split and 7.9 → 1.8 %
  by ADR 0059 after compile-surface wave 3); the shrink-only 1.8 % ceiling is
  what enforces it. The 10 reachable public headers transitively include
  `exec/instance/instance_file_io.hpp` or the runtime JSON helpers and are the
  recorded floor. Wave 1 crossed the 60 % milestone, wave 3 the 40 % milestone,
  and wave 4 completed the pair programme.
- **`json_direct_carriers`**: the count of public non-`detail/`, non-shim
  headers that include `nlohmann/json.hpp` directly. It drops one per converted
  header, so a conversion wave is visible immediately. Today 8; the 8 target —
  the intentional non-convertible floor (`chrono/composite_sink.hpp`,
  `core/{enum_traits,json_field,pch,settings_io}.hpp`,
  `exec/instance/instance_file_io.hpp` and
  `runtime/{thread_spec_settings_json,worker_thread_json}.hpp`) — is met
  exactly, so the row carries no date (ADR 0032, wave 4 measured in ADR 0035,
  lowered 16 → 8 by ADR 0059).
- **`header_closure_over_50`**: the count of public headers whose project-include
  closure contains more than 50 headers. Today 2 (lowered 6 → 3 by ADR 0053
  after the synchro declaration split, lowered 3 → 2 by ADR 0065 after
  `hw/can/com/virtual_can_driver.hpp` became a declaration surface, and raised
  2 → 4 by ADR 0075 after including existing owning-module headers in
  `app/application.hpp` and the two `hw/can/com` headers, and lowered 4 → 2 by
  ADR 0079 after both CAN bridge headers became declaration surfaces over
  compiled `Impl`); ceiling 2, target 2, no date. The two public headers over
  50 are the accepted template/class floors `app/application_events.hpp` (70)
  and `logging/iceoryx2_logger.hpp` (63); the CAN bridge closures are 43 each.

The TSV has five tab-separated columns:
`# metric<TAB>value<TAB>target<TAB>target_date<TAB>adr` (ADR 0049). `adr` is
`-` or a `docs/adr/` file name; a non-`-` value must name an existing record
that mentions the metric. `check_build_budget.py` compares every enforced row
with the committed baseline loaded from `HEAD` by default (`--git-ref REF` or
`--baseline PATH` selects another ref or file): raising a ceiling or target, or
removing or extending a target date, fails unless the row names a valid ADR,
while lowering a ceiling remains shrink-only and needs no ADR. A legacy
four-column baseline is accepted with an implicit `adr="-"`, and an absent
baseline is treated as empty. The report-only `incremental_p95_ms` row is
excluded from relaxation checks.

`header_closure_over_50` is now met at 2/2 with no target date (ADR 0079
lowered it 4 → 2 after the CAN bridge declaration surfaces; ADR 0075 had
raised it from 2 after the namespace-exception shrink; ADR 0065 had lowered it
from 3 after the virtual CAN driver declaration surface). The
two JSON rows keep their shrink-only ceilings without a date, so they fail
only above the ceiling or below it until it is lowered. All of them
are computed from the include graph without a compiler.
`cmake/header_graph.py` is the single closure walk, shared with the JSON-free
and header-closure gates. The out-of-line program's per-module table, keep list
and wave ladder come from `cmake/audit_json_carriers.py` (ADR 0032, ADR 0033). The
incremental compile p95 is measured with Clang
`-ftime-trace` over a fixed translation-unit sample and written to the same
file; it is report-only. The decision record is ADR 0030; the baseline/ADR
governance is ADR 0049.

The opt-in MCAP storage-benchmark adapter (`benchmarks/recorder/CMakeLists.txt`)
is the sole exception that re-enables `-fexceptions` after `nexigen_options`:
`mcap_bench_exceptions` is an isolated interface target linked after
`nexigen_options` on the benchmark target only. MCAP's writer contains an
explicit `throw`, so a regression that puts `-fno-exceptions` last fails the
MCAP compile itself; production targets never link or inherit this exception
(ADR 0048).

### Sampled header cost

```sh
python3 cmake/measure_header_cost.py --build-dir build-release-com --output quality/header-cost.tsv
python3 cmake/measure_header_cost.py --build-dir build-release-com --runs 5 --warmup 1
python3 cmake/measure_header_cost.py --self-test
```

`cmake/header-cost-sample.txt` names 49 headers (47 before ADR 0079 appended
`hw/can/com/can_receiver.hpp` and `hw/can/com/can_transmitter.hpp`; 49 before
ADR 0077 dropped
the two deleted application support samples):
the most-included public header
of each module plus the recorded heavy headers (including the metrics meter,
provider, telemetry-core and synchro declaration samples added by ADR 0050 and
ADR 0053, the six wave-3 samples added by ADR 0059: `tracing/tracer.hpp`,
`tracing/scoped_span.hpp`, `tracing/composite_trace_sink.hpp`,
`metrics/instrument_helpers.hpp`, `app/supervision_settings.hpp` and
`logging/log_daemon_config.hpp`, and the wave-4 support/private samples
added by ADR 0062: `app/detail/application_impl_state.hpp`,
`exec/control/detail/execution_time_monitor.hpp`,
`exec/suite/detail/suite_runtime_state.hpp`,
`synchro/detail/sync_generator_impl.hpp`,
`synchro/detail/sync_consumer_impl.hpp` and
`synchro/detail/sync_runner_impl.hpp`, and the wave-5 public-closure sample
added by ADR 0065: `hw/can/com/virtual_can_driver.hpp`, closure 60 → 16). The tool validates every sampled header, then
compiles each one standalone (`-fsyntax-only`) with the project's semantic
front-end flags of the widest project translation unit in the build's
compilation database: `--warmup` discarded warmup compiles per header (default
one) followed by `--runs` measured rounds (default three) in rotated,
interleaved header order. It records median, p95, maximum, `runs` and
`spread_pct = 100 * (max - min) / median` (0.0 when median ≤ 0) per header with
the compiler, flags and date. `quality/header-cost.tsv` starts with
`# protocol	measure-header-cost-v1	warmup=<n>	rounds=<runs>` and a nine-column
header (`header`, `median_ms`, `p95_ms`, `max_ms`, `compiler`, `flags`, `date`,
`runs`, `spread_pct`); the old seven columns keep their names/order/format and
all `#` lines are skipped by parsers. Protocol v1 applies to the wave-4
48-header measurement and the wave-5 49-header measurement as well; deterministic graph metrics decide, timing is
corroborating evidence only. Optimizer, LTO and codegen flags are
dropped: the sample measures the front-end parse cost.

This is **not** a pre-commit gate, because runners vary by more than the
improvements we chase. The release bar's `header-cost` row runs the measurement
into a temporary file (default `--runs 3 --warmup 1`: 49 warmup + 147 measured =
196 compiles), parses the nine-column rows, fails when the tool fails, a row is
malformed or a sample's maximum exceeds the 5 000 ms hard bound, and reports the
sample median, p95 and worst `spread_pct` with its header. It does not compare
against recorded numbers or gate on spread. A runner without a configured
`build-release-com` reports the row as SKIP. The committed `--runs 5` evidence
run (2026-12-22, compile-surface wave 6, ADR 0079) covered 49 headers
(protocol v1, 294 compiles, 2 min 35 s): max median **1 313.1 ms**, max
p95/max **1 319.2 ms** (`app/detail/application_impl_definitions.hpp`), spread
range 1.2 %–18.2 %, worst spread **18.2 %** (`metrics/instrument_helpers.hpp`);
new CAN rows: `hw/can/com/can_receiver.hpp` median 734.1 ms / p95 756.0 ms /
spread 17.5 %, `hw/can/com/can_transmitter.hpp` median 729.3 ms / p95 742.7 ms
/ spread 15.7 %. Unchanged controls against the 47-row ADR 0078 calibration
baseline drifted −2.48 % … +2.14 % (all within the ADR 0060 15 % bound); a
re-run had comparable control drift but a worse 24.3 % spread tail, so the
first run was retained. The spread tail makes the timing comparison
inconclusive as proof under ADR 0060; deterministic closures (55/53 → 43,
ceiling 4 → 2) decide. The previous 47-row calibration run (2026-12-22,
ADR 0078) had max median 1 305.0 ms, max p95/max 1 328.6 ms, spread
1.4 %–17.1 % (worst `chrono/timestamp.hpp` 17.1 %); controls moved
−9.2 %…−1.0 % except `synchro/sync_generator.hpp` +47.0 % from ADR 0075's
includes (old-artifact comparison inconclusive).
The compiler-free `nexigen_measurement_calibration_test` (ADR 0078) checks
`cmake/header-cost-sample.txt` against the artifact rows, header existence,
protocol, nine columns, run counts, timings and dates. The previous wave-5
artifact had 49 rows with the two ADR-0077-deleted rows still recorded; the
pre-shrink run had max median 1 362.7 ms, max p95 1 412.1 ms and worst spread
18.7 % (`exec/instance/detail/instance_stop.hpp`), also inconclusive; ADR 0077
dropped the two deleted support rows. The previous wave-4 run had 48 rows,
max median 1 418.5 ms, max p95/max 1 448.4 ms and worst spread 19.1 %
(`metrics/instrument_helpers.hpp`; also inconclusive — ADR 0062). The previous 41-header
baseline ran max median 1 594.0 ms, max p95/max 1 602.7 ms and worst spread
13.2 %, so a FAIL on a loaded runner means re-measure on a quiet machine, not
relax a header.

**Decision rule (ADR 0060).** Deterministic include-graph metrics
(`check_build_budget.py`, JSON-free and closure gates) decide compile-surface
budget/floor/closure changes; sampled header cost and the report-only
incremental p95 are corroborating evidence only. Before/after timing must use
the warmup/interleaved protocol in the same session on a quiet host; if an
unchanged control header drifts by more than **15 %** median (or a run reports
an unstable spread), the timing result is inconclusive and re-run, and must not
be cited as evidence for a budget change. The 15 % bound is a decision-process
rule, not a release-bar failure threshold. `cmake/measure_header_cost.py
--self-test` is compiler-free and CTest registers it as
`nexigen_measure_header_cost_selftest`.

### Latency budget and regression

```sh
cmake -S . -B build/latency -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DNEXIGEN_BUILD_LATENCY_BENCHMARKS=ON \
  -DNEXIGEN_ENABLE_COM=ON
cmake --build build/latency --target nexigen-latency --parallel 2
scripts/run-latency.sh build/latency
python3 cmake/check_latency.py --root .
python3 cmake/check_latency.py --root . --report
python3 cmake/check_latency.py --root . --budget --history quality/latency-history.tsv
python3 cmake/check_latency.py --root . --self-test
```

`benchmarks/latency/` builds only with `NEXIGEN_BUILD_LATENCY_BENCHMARKS=ON` and
measures five scenarios on `CLOCK_MONOTONIC_RAW` with the measuring thread pinned
by `sched_setaffinity`: `supervisor_tick`, `com_publish_receive`,
`logging_emit_drain`, `recorder_capture_pwrite` and `waitset_try_wait_drain`.
The `recorder_capture_pwrite` label follows P3-40; the shipped `SessionWriter`
segment write is `write(2)`, so the row measures the real capture → segment-write
path. `waitset_try_wait_drain` similarly follows the roadmap label and measures
`EventListener::try_wait`; `com::WaitSet` has no `try_wait`.
Each repeat is 25 % warmup plus 10 000 samples, five repeats per scenario, and the
reported p50/p99/p99.9/max is the median of the repeats.

`scripts/run-latency.sh` writes `quality/latency.tsv` atomically (temporary file
then rename). The file is a nightly artifact, is never committed and is not part
of a pull-request build. `cmake/check_latency.py` enforces the header, one row
per scenario, non-negative integers, samples ≥ 10 000, repeats ≥ 5 and a
`last_run` no older than seven days; a differing `method` between rows warns
that the series is not directly comparable. `--report` prints the p99.9 per
scenario and the host. `--self-test` covers every rule, and
`tests/quality/latency_gate_test.py` exercises the same cases against a temp
artifact. `benchmarks/latency/tests/latency_binary_test.py` covers the
refused-pin, COM-missing and delay-injection paths at the binary level; it is
registered as a CTest entry when the benchmark option and tests are enabled. A
COM build runs the five scenarios, asserts the six-line artifact, and reruns
with `NEXIGEN_LATENCY_INJECT_NS=431` to assert the budget gate fails naming
`supervisor_tick`/budget/measured and passes when the supervisor budget is
loosened; a COM-free build asserts exit 2, the missing-option message and no
partial artifact. The
`nexigen_latency_isolation_test` CTest configures a temporary default tree and
an opt-in tree and asserts that only the latter has `nexigen-latency` and that
the `nexigen_exec` sources and compile definitions are identical, so the
“default build excludes” and “no production instrumentation” scenarios are
mechanical rather than manual.

`cmake/check_latency.py --budget` enforces `quality/latency-budget.tsv`
(`scenario<TAB>metric<TAB>budget_ns<TAB>slack_pct<TAB>target_date<TAB>adr`, one
row per metric: `latency.p999` for all five scenarios plus `jitter.p999` for
`supervisor_tick`). The absolute rule fails when a measured p99.9 exceeds
`budget_ns`; the regression rule reads the non-committed
`quality/latency-history.tsv`
(`# last_run<TAB>method<TAB>scenario<TAB>p99_9_ns<TAB>host<TAB>cpu`, one row per
scenario per run, newest last) and fails only when the current five-run median
(four prior runs plus the current run) exceeds the previous five-run median by
both >15 % and >2σ of those five runs; one bound alone reports the movement and
passes. Nine prior runs and a matching `method` are required (a missing/short
history or a method change fails asking for a complete history or a fresh
baseline). A `slack_pct` increase against the committed budget file (`--baseline`
or `git show HEAD:quality/latency-budget.tsv`) or an expired `target_date`
requires a row ADR naming the `latency` gate; a missing budget file fails. The
delay-injection hook `NEXIGEN_LATENCY_INJECT_NS` lives only in the benchmark
`supervisor_tick` harness and makes the gate fail at the baseline p99.9 when the
budget is not loosened. The decision record is ADR 0039.

The release bar's `latency` row runs the budget gate: `FAIL` on a budget or
regression breach or a missing budget/history file, `PASS` otherwise, and `SKIP`
only when the current `quality/latency.tsv` artifact is absent (`--strict`
turns that skip into a failure). The report-only checker path (without
`--budget`) remains available for schema/freshness and `--report`.

The schedule-only `latency-nightly` job in `.github/workflows/ci.yml` runs on
`[self-hosted, linux, nexigen-cgroup]`, configures with the benchmark switch and
COM enabled, runs the five scenarios, enforces the artifact schema/freshness,
restores/appends/saves/uploads `quality/latency-history.tsv` from the Actions
cache even on failure, and then runs
`check_latency.py --root . --budget --history quality/latency-history.tsv`. It is
never triggered by a pull request.

### Supply chain

```sh
scripts/run-release-artifacts.sh
scripts/run-abi-check.sh <previous-tag> HEAD
python3 cmake/check_supply_chain.py --root . --require-osv --require-abi
```

`cmake/gen_sbom.py` reads the `FetchContent_Declare` pins and emits a
CycloneDX 1.5 document (`quality/sbom.cdx.json`) with every vendored dependency
(name, tag or commit, hash/reference) plus the probed system packages.
`scripts/run-release-artifacts.sh` runs `osv-scanner` over it when the tool is
installed. `scripts/run-abi-check.sh` builds two revisions with
`BUILD_SHARED_LIBS=ON` and compares every `libnexigen_*.so` with `abidiff`; a
removed/changed symbol is written to `quality/abi-report.txt` and fails.

The gate fails on a missing pinned component, a high/critical OSV finding, or a
removed symbol; a missing OSV/ABI report is `SKIP` locally and `FAIL` in the
nightly/tag jobs (`--require-osv` / `--require-abi`). Prerequisites:
`osv-scanner`, `abigail-tools` (`abidiff`), `clang`/`gcc`, `cmake`, `ninja`.

### Mutation testing

```sh
scripts/run-mutation.sh build/mutation
python3 cmake/check_mutation.py --root .
```

Configures a Clang build with Mull's compiler plugin
(`-fpass-plugin=/usr/lib/mull-ir-frontend-18 -grecord-command-line`), builds
`nexigen_core_tests`, `nexigen_chrono_tests` and `nexigen_com_tests`, and runs
`mull-runner` on each. The script writes `quality/mutation.tsv` and the top
survivors to `quality/mutation-survivors.tsv`; the gate compares the score with
the `mutation.score` rows in `quality/ratchet.tsv` and fails a report older than
seven days.

The score is honest about what it measures (change
`honest-mutation-measurement`, D1-D4):

- **Product-only denominator.** Mutants in `tests/` are the instrument, not the
  subject, and are excluded from both the count and the score.
- **Single ownership.** A mutant belongs to the module whose
  `include/nexigen/<module>/` or `src/<module>/` directory contains it.
  Everything else is *borrowed*: counted in the `borrowed` column for
  visibility, never in `mutants` or `score`. A shared `core` header therefore
  cannot be scored three times.
- **Repeated, serialized runs.** Each module runs twice
  (`MUTATION_RUNS=2`) with one Mull worker (`MUTATION_WORKERS=1`). A mutant is
  killed only when every run kills it, a timeout only when every run times out,
  and any mixed result survives.
- **Strict, not effective.** `score` is `killed / mutants`; a timeout is
  **not** a kill. The `effective` score `(killed + timeout) / mutants` is a
  diagnostic only and never the floor. To stop a module gaming strict by
  hanging everywhere, a module whose timeouts exceed **15%** of its mutants
  fails the gate even when strict passes.

`quality/mutation.tsv` has eight columns:

```text
# module	mutants	killed	survived	timeout	score	borrowed	last_run
core	159	144	11	4	90.6	179	2026-12-21T06:43:35Z
```

`mutants` is `killed + survived + timeout`; `score` is the strict score.
`check_mutation.py` rejects an arithmetically inconsistent row, a strict score
below the floor, a timeout share above 15%, and a report older than seven days.

Recompute the reported rows from reports already on disk without rerunning
Mull (the report mtime becomes `last_run`):

```sh
scripts/run-mutation.sh --rescore build/mutation
```

The accounting is self-tested before it sees a real run:

```sh
python3 cmake/mutation_score.py --self-test
python3 cmake/check_mutation.py --self-test
```

Mull's cache key can reuse stale results across test-suite changes, and running
several mutant binaries at once makes the timing-sensitive suites flap. The
nightly invocation therefore disables the cache and serializes execution:

```sh
MUTATION_RUNS=2 MUTATION_WORKERS=1 MUTATION_NO_CACHE=1 \
    scripts/run-mutation.sh build/mutation
```

Serialized measurement is the honest baseline. The parallel `com` run used to
report 100.0% because the test process failed under contention for every
mutant; the serialized pre-test baseline was 50.0%. Mutation wave 1
(`mutation-wave1`, ADR `0070-mutation-wave1.md`) re-measured the current tree
with the serialized no-cache two-run protocol: fresh baseline
`core 84.9 / chrono 60.9 / com 61.8`, final behavior tests
`core 144/159 = 90.6 / chrono 259/304 = 85.2 / com 263/304 = 86.5`, timeout
shares `2.5 % / 0.3 % / 0.3 %`; the three `mutation.score` ratchet floors are
`core 90.0 / chrono 80.0 / com 80.0` (ADR 0070). Residual equivalent,
unreachable and hard-to-inject survivors remain in
`quality/mutation-survivors.tsv` and ADR 0070. A module that falls below its
floor still needs either targeted tests or a documented floor re-baseline.

Prerequisites: `mull-18` (Cloudsmith repository, LLVM 18 plugin), `clang`,
`cargo` (the `com` target links iceoryx2). The CI `mutation-nightly` job installs
Mull and runs the same commands. Trimming a module from the job requires an ADR
that names the module and the reason; silently dropping one fails the
`mutation.score` coverage of the ratchet.

### Static analyzer

```sh
python3 cmake/check_fanalyzer.py --build-dir build-cov-com-honest --jobs 16
```

Re-compiles every `src/` translation unit from the compilation database with
GCC `-fanalyzer -fsyntax-only` and fails on any `[-Wanalyzer-*]` diagnostic.
Accepted findings live in `cmake/analyzer-baseline.tsv`
(`path<TAB>line<TAB>check<TAB>deadline<TAB>reason`); an entry whose deadline has
passed fails the gate. The nightly `analyzer-nightly` job configures a COM build,
builds the generated transport headers, and runs this script.

### Viewers

See the viewer tier above: it needs `cargo` because the viewers link
`nexigen::com`, but no display.

## Bypass

```sh
SKIP_QUALITY_GATES=1 git commit ...
```

This skips both stages. The pre-push hook still runs the whole-tree gates, so an
emergency commit cannot be pushed without the checks unless the variable is set
again.

## The ratchet

`quality/ratchet.tsv` is the only place a quality threshold lives. CMake, CI and
this page read it; none of them repeats a number. The format is strict TSV:

```
# gate	scope	floor	target	target_date	adr
coverage.total	-	<floor>	<target>	<target_date>	-
coverage.module	exec	<floor>	<target>	<target_date>	<adr or ->
coverage.module.com	app	<floor>	<target>	<target_date>	<adr or ->
```

A `coverage.module.com` row is the COM-build floor for that module and applies
only when `NEXIGEN_ENABLE_COM=ON`; the plain `coverage.module` row stays the
non-COM floor. The two builds compile different source sets for a few modules —
the COM build adds the iceoryx2 policies and transport paths — so one number
cannot be honest for both. The COM row never replaces or lowers the non-COM
row, and every covered module still needs a plain row, so the gate cannot pass
a module by omission.

Rules enforced by `cmake/check_ratchet.py` (in the pre-commit hook and CI):

- the header and every row are exactly six tab-separated fields, with no inline
  comment and no trailing whitespace, so CMake (`file(STRINGS)`) and Python
  (`csv`/`split`) parse the same bytes;
- `target` must be at least `floor`, and a target above the floor needs a
  `target_date`;
- `floor` and `target` may only rise relative to the revision the gate loads as
  its baseline (default: the file at `HEAD`);
- an `adr` value is `-` or a file under `docs/adr/` whose text mentions the
  gate. A decrease is accepted **only** when its row names that ADR.

The escape hatch is therefore a decision record, never a silent edit:

```sh
# deliberately lower a floor
$EDITOR quality/ratchet.tsv        # set adr to 0009-<decision>.md
$EDITOR docs/adr/0009-<decision>.md  # name the gate and record the measured value
python3 cmake/check_ratchet.py --root .
```

CI never passes a floor: the coverage jobs configure with
`-DNEXIGEN_COVERAGE_RATCHET=<path>` and CMake builds
`NEXIGEN_COVERAGE_MODULE_GATES` from the rows whose scope is built.

### Accepted residual floors

These remainders are accepted floors, not forgotten debt. They were decided in
[ADR 0059](../adr/0059-compile-surface-wave3.md),
[ADR 0062](../adr/0062-compile-surface-wave4.md),
[ADR 0063](../adr/0063-coverage-debt-wave3.md) and
[ADR 0065](../adr/0065-compile-surface-wave5.md):

- **Closure > 50 (2 public headers):** `app/application_events.hpp` (70) and
  `logging/iceoryx2_logger.hpp` (63). Template/full-class bodies dominate;
  splitting them would add support headers without a measured payoff
  (ADR 0065; measured after ADR 0075/0079). The CAN bridge headers
  `hw/can/com/can_receiver.hpp` and `hw/can/com/can_transmitter.hpp` left this
  list in wave 6 at closure 43 each (ADR 0079).
- **JSON reach 1.8 %:** 8 intentional JSON direct carriers across 10 reachable
  public headers (10/556). They are deliberate keepers (ADR 0059/0065).
- **Measured closure floors:** `telemetry_core_impl` 74 (template-bound
  `TracerProvider`/`MetricProvider`/policy sinks),
  `application_impl_definitions` 99, `application_impl_state` 53,
  `application_instruments_definitions` 76, synchro supports 86/75/84 and exec
  supports 17/20 (ADR 0062/0065/0077).
- **Coverage:** 7 files / 14 lines of declared exclusions, and classified
  defensive lines `com` 70 / `app` 48 (ADR 0063).
- **Rule:** revisit only when a new deterministic fault-injection seam or a
  stable measured compile-time win appears. Do not chase 100 % coverage or
  zero closure for their own sake; do not lower floors or widen exclusions.
  Active dated debt stays separate: the tidy baseline (2027-03-31), the
  scenario target 100 % (2027-03-31), and mutation floors below measured
  scores.

## Coverage

```sh
scripts/validate.sh --tier coverage
```

Configures `build-coverage` with `-DNEXIGEN_ENABLE_COVERAGE=ON`, builds it, and
runs the `coverage` target. Every floor comes from `quality/ratchet.tsv`; the
target passes `--require-exclusion`, so a compiled file that produced no gcov
data fails the run unless a row in `cmake/coverage-exclusions.tsv` declares it.

The denominator is the compiled source set, not the set of files gcov happened
to touch: a built file that no test executes scores 0 %. The report prints line
and branch percentages per module (gcov runs with `-b`), and the `coverage.branch`
rows gate branch coverage just like `coverage.module` gates lines. A module with
a declared branch floor but no branch data fails instead of passing silently.
The report prints the declared exclusions with their file/line counts and their
reason. Test-only tool sources — every compiled source or header under `tools/`
whose path has a `tests/` segment or whose basename stem ends in `_test`/`_tests`
— are reported separately as `test-only: N file(s), M line(s)` and excluded
from the scored module and aggregate line/branch ratios; product headers they
exercise still count. Test-only tool tests remain colocated under their tools;
`cmake/coverage-exclusions.tsv` stays at its 7 COM / 2 non-COM product rows and
never lists a test path. `coverage_report.py --self-test` is registered in CTest
as the compiler-free `nexigen_coverage_report_selftest`.

The canonical coverage tiers have report-only wall-time budgets as well
(`coverage` and `coverage-com` rows of `quality/test-cycle-budget.tsv`); the
same `python3 cmake/report_test_cycle.py --root .` report reads
`build-coverage/validate-coverage.log` and
`build-coverage-com/validate-coverage-com.log`, prints `unknown`/`SKIP` when a log
or `Total Test time (real)` line is absent, and warns without failing on any
overrun (ADR 0068). The budgets are planning ceilings, never coverage-floor,
ratchet, release-bar or CI timing assertions.

A non-COM floor is set to the measured value: `coverage_report.py` compares the
displayed tenths with a 0.05 tolerance, which absorbs the one- or two-line drift
gcov shows between identical runs. A `coverage.total` floor raised to its
measured value has no headroom: the COM viewer-enabled tree measures
47 126 / 49 385 = 95.4 % against the 95.2 % floor (recorded floor unchanged by
ADR 0063). Any change that moves the scored line set (a removed source
file, a built TU that gains or loses scored lines, a quarantined test that was
the only coverer of a path) must re-run both coverage tiers before
`quality/ratchet.tsv` is touched. Branch counters move by a whole branch
(0.09–0.5 points), so branch floors keep 0.5–0.7 points of headroom instead.
The COM build scores a different source set, so it reads `coverage.module.com`
rows where they exist: those are set the same way from the COM measurement.
Modules that are compiled only in the COM build (`synchro`) keep their plain
`coverage.module` row; the COM tree is where it is scored, so that run is the
only one that enforces it.

The same gate in the COM tree (the CI `coverage-com` job) is:

```sh
scripts/validate.sh --tier coverage-com --j 64
```

It configures a fresh `build-coverage-com` with `-DNEXIGEN_ENABLE_COM=ON`,
`-DNEXIGEN_ENABLE_COVERAGE=ON`, fault injection and MCAP, all three
`-DNEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}=ON` and all three
`-DNEXIGEN_{CANVIEW,LOGVIEW,VIDEOVIEW}_GUI=OFF`, shares the ratchet through
`-DNEXIGEN_COVERAGE_RATCHET`, and runs the `coverage` target. The tree is
removed first because the report globs every `.gcno` under the build dir: a
tree left by an older generator would leak stale notes into the denominator.
This is the lane that scores `synchro`, the `.com` module overrides and the
`canview`/`logview`/`videoview` buckets. For an offline run, point
`NEXIGEN_ICEORYX2_SOURCE_DIR` at an existing clone; the tier passes it as
`-DFETCHCONTENT_SOURCE_DIR_ICEORYX2` so CMake does not clone `iceoryx2` again.

The aggregate scope is selected from the configuration: COM with all three
headless viewers uses the `coverage.total com-viewers` row (measured floor
95.2, target collapsed to the floor with date `-` by ADR 0058); COM without
viewers keeps `coverage.total com`; non-COM uses `coverage.total -`. The 2026-12-20 `test-architecture-hygiene` baseline (before wave 3) reported
47 028 / 49 335 = 95.3 % lines (branch 25 233 / 30 019 = 84.1 %; test-only 29
files / 7 604 lines = 13.4 %), with `canview` 3 653 / 4 071 = 89.7 %,
`logview` 2 889 / 3 163 = 91.3 %, `videoview` 1 349 / 1 453 = 92.8 %,
`tools` 4 771 / 5 075 = 94.0 % and `tools-hw` 110 / 110 = 100.0 %; the non-COM
tier reported 26 917 / 27 846 = 96.7 % lines (branch 15 209 / 17 584 = 86.5 %;
test-only 1 file / 1 328 lines = 4.6 %), `tools` 1 584 / 1 619 = 97.8 %
(branch 947 / 1 062 = 89.2 %) and `hw` 197 / 197 = 100.0 %.

The 2026-12-20 `coverage-debt-wave3` closure (ADR 0063) closed the remaining
dated rows with deterministic tests in existing suites, raised only measured
floors and added no exclusions (still 7 files / 14 lines):
`coverage.module.com app` **1 937 / 1 985 = 97.6 %** (recorded floor/target
97.5), `coverage.file include/nexigen/phm/claim_publisher.hpp` **31 / 31 =
100.0 %**, `coverage.file include/nexigen/phm/supervised_entity.hpp` **72 / 72
= 100.0 %** and `coverage.file src/chrono/time_sync_monitor.cpp` **55 / 55 =
100.0 %** (all three 100.0 floors/targets, branch 14 / 14, 39 / 42 and 37 / 40
respectively), `coverage.module com` **2 680 / 2 750 = 97.5 %** (recorded floor
97.4, branch 1 103 / 1 239 = 89.0 % above the 87.3 floor). Product-only
viewer/tool floors rose to measured values: `canview` 89.7, `logview` 91.3,
`videoview` 92.8 and plain `coverage.module tools` 97.8 (non-COM measurement;
the COM bucket keeps `coverage.module.com tools` 94.0). Canonical tiers after
the change: non-COM **26 961 / 27 883 = 96.7 %** (branch 15 271 / 17 645 =
86.5 %), 50/50 tests, `app` 1 143 / 1 169 = 97.8 %, `tools` 1 584 / 1 619 =
97.8 %; COM viewer-enabled **47 126 / 49 385 = 95.4 %** (branch
25 355 / 30 115 = 84.2 %), 156/156 tests, `app` 97.6 %, `com` 97.5 %, `phm` 96.8 %,
`canview` 89.7 %, `logview` 91.3 %, `videoview` 92.8 %, `tools` 94.0 %,
`tools-hw` 100.0 %. The remaining 70 `com` uncovered lines and 48 `app` lines
are classified by `path:line` and reason in ADR 0063 (defensive
OS/transport/error arms and private invariants; no new fault-injection seams,
production edits or exclusion-table rows).
Configuring coverage with only one or two viewers fails with an error naming
all three `NEXIGEN_BUILD_{CANVIEW,LOGVIEW,VIDEOVIEW}` options, and a missing
`coverage.total` row for the selected scope fails configure instead of leaving
the aggregate gate disabled.

The 2026-12-19 `coverage-debt-wave2` closure (ADR 0058) closed all six dated
coverage rows with measured floors and no exclusions added:
`coverage.module tools-hw` 110 / 110 = 100.0 % (branch 71 / 74 = 95.9 %;
hardware help tests included and `tools/detail/can_hw_tool.hpp` in the same
bucket), `coverage.module hw` non-COM 197 / 197 = 100.0 % (branch 152 / 162 =
93.8 %) and `coverage.module.com hw` 713 / 741 = 96.2 % (branch 402 / 461 =
87.2 %), `coverage.module com` 2 672 / 2 750 = 97.2 % (recorded floor 97.1),
`coverage.branch com` 87.4 % (floor 87.3), and `coverage.total com-viewers`
53 997 / 56 706 = 95.2 % (branch 27 431 / 33 748 = 81.3 %). Every closed row cites ADR 0058;
`cmake/coverage-exclusions.tsv` remains 7 files / 14 lines. The canonical COM
tier passes 156/156 tests and the non-COM tier 50/50; `coverage-com` now also
runs `nexigen_can_tool_common_tests` against the extracted hardware-tool
orchestration, and `nexigen_can_tool_cli` exercises the two hardware binaries'
help, invalid-option and fail-fast paths.

## Viewers tier

```sh
scripts/validate.sh --tier viewers --j 64
```

Configures `build-viewers` with `-DNEXIGEN_ENABLE_COM=ON`, all three
`NEXIGEN_BUILD_*VIEW=ON`, and all three `*_GUI=OFF`, then builds the viewer
binaries and headless test executables and runs every
`nexigen_{canview,logview,videoview}_*` test. It needs the Rust toolchain
(`cargo`) because the viewers link `nexigen::com`; it never opens a window.
The CI `viewers` job runs the same configure/build/test triple as the quick
headless contract check. The canonical COM coverage tier (`coverage-com`, CI
job `coverage-com`) also configures all three headless viewers and scores
`canview`, `logview` and `videoview` as separate buckets under the `com-viewers`
aggregate scope; the fast `viewers` tier does not replace that coverage gate.

## Flakes and quarantine

No gate retries a test. `cmake/check_flake_policy.py` fails the hook when
`CMakeLists.txt` or a workflow reintroduces a `--repeat until-pass` retry.

A test that is observed failing intermittently goes into `cmake/quarantine.tsv`
with four tab-separated fields:

```
# test	owner	deadline	reason
```

The header-only table with zero data rows is valid: CMake writes an empty
`CTEST_CUSTOM_TESTS_IGNORE`, so no test is ignored, and
`cmake/check_flake_policy.py` passes. A row with a test name adds it to the
ignore list; a past deadline fails the gate and names the test and owner. The
nightly `flake-nightly` job configures with
`-DNEXIGEN_RUN_QUARANTINE=ON` (which stops ignoring the entries), runs the
quarantined set plus a fixed suite sample 20 times with
`scripts/run-flake-report.sh`, writes `quality/flake-report.tsv`, and fails when
the measured rate exceeds the `flake.rate` ceiling from `quality/ratchet.tsv`.

Re-admit a quarantined test only after its root cause is fixed and a recorded
loop of 1 000 consecutive clean runs on a quiet host has passed; remove its row
in the same change. The requirement and scenarios live in
`quality/definition-of-done`.

The 2026-12-20 `test-architecture-hygiene` work root-caused both known
timing-sensitive suites without adding retries, quarantine rows or blanket
timeout inflation. The ASan COM `nexigen_synchro_tests` `generator faulted
restart` failure came from arming the clock fault before the first epoch event
was delivered, so some runs had no prior epoch to compare against after
restart; the test now pumps one event through the consumer set before arming
the fault, and runner/integration waits use bounded event-driven conditions
instead of fixed sleeps. The Release COM `nexigen_logging_tests` idle
wake/stop and newer-barrier tests used tight scheduler-dependent bounds and a
50 ms request-record sleep; the idle bound is a generous bounded deadline and
the superseded-barrier test observes the recorded request through a test-only
`NEXIGEN_LOGGING_TESTING` accessor; the strict Release latency benchmark keeps
its pinned measurement placement through the metered/anti-spam and suppression
windows without changing the then-current 20 ns gate (now 25 ns per
ADR 0073). Both suites were then verified by 100
consecutive clean runs in each canonical cell and the full sequential matrix.

## CI

`.github/workflows/ci.yml` runs the same scripts (the `Complexity` job builds
the `complexity-check` target, and the coverage job runs the gated target), so a
green local hook is the same verdict as CI, one round-trip earlier.

### Opt-in real-cgroup job

`nexigen_exec_time_budgets_tests` runs its real-hierarchy check on a delegated
cgroup v2 subtree when one is available and skips otherwise, so the default
container CI stays portable. Dispatch the `real-cgroup` job manually
(`workflow_dispatch` with `real_cgroup: true`) on a runner carrying the
`nexigen-cgroup` label; it sets `NEXIGEN_REQUIRE_REAL_CGROUP=1`, which turns an
unavailable delegation into a test failure instead of a skip.
