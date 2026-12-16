# Design

## Context

See `proposal.md` — Why. Checked facts at the start of this change (2026-12-16, clean tree at
`763d95c`):

- `openspec/changes/archive/2026-12-16-decompose-exec/` exists; 24 task checkboxes are `[x]`;
  ADR 0046 is present; `TODO.md` has the `[x] decompose-exec` entry with the outcome; the tree
  facts match the archive (32 targets in 19 modules, 68 direct edges, 612 headers = 567 public
  + 45 detail, 247 `src/` `.cpp`, `exec` type `INTERFACE` / 63 headers, `app` 33 headers).
- `openspec/changes/archive/2026-12-16-latency-budget/` exists with five files; all 15 task
  checkboxes are `[ ]`. Absent from the tree: `quality/latency-budget.tsv`,
  `docs/adr/0039-latency-budget.md`; `cmake/check_latency.py` has only the artifact checker
  (`--root`, `--report`, `--self-test`) and no `--budget`/regression rule;
  `cmake/release_bar.py`'s `latency` row is report-only (`SKIP`/`PASS`, no threshold);
  `benchmarks/latency/` has no delay injection; there is no
  `exec.supervisor.tick_jitter_us` metric. `CHANGELOG.md` has a `latency-baseline` section
  but no `latency-budget` section; `docs/agents/quality-gates.md` still says the budget,
  regression rule, injection and metric belong to the follow-up `latency-budget` change.
- The only non-archive artifact changed by the premature `openspec archive latency-budget`
  was `openspec/specs/quality/latency/spec.md`: commit `763d95c` appended five requirements
  (10 scenarios lines? 5 requirements, 6 scenarios) starting at
  `### Requirement: A budget is recorded per scenario`; the parent of `763d95c` has the
  pre-archive six-requirement measurement spec.
- Current facts from `check_architecture_docs.py --root . --show-facts`: modules 19,
  headers 612/567/45, source_cpp 247, capabilities 196, requirements 1494, scenarios 4251,
  adrs 44, archived_changes 309.
- No concurrent/atomic component or memory layout is involved; no `alignas(64)`, shard sizing
  or `std::memory_order` decision exists in this change.

## Goals / Non-Goals

**Goals:**

- Restore `openspec/changes/latency-budget/` as an active, valid, unimplemented change
  (0/15 tasks), with its original `.openspec.yaml` (`created: 2026-12-13`) and delta spec.
- Restore `openspec/specs/quality/latency/spec.md` to the pre-archive six-requirement
  measurement contract so specs do not promise an unimplemented budget gate.
- Make `TODO.md` state the truth: `decompose-exec` done with accurate follow-up note; `P3-40`
  open with a precise 2026-12-16 status pointing at the restored active change and its remaining
  deliverables; all other entries untouched.
- Refresh generated facts and add a `CHANGELOG.md` record; keep all docs/traceability gates
  green.

**Non-Goals:**

- Implementing any part of `latency-budget` (no budget file, `--budget` checker mode, regression
  rule, injection hook, metric, ADR 0039, docs update, or closing P3-40).
- Reverting or editing any `decompose-exec` code, architecture fact, ADR 0046, target, header
  or test; reverting the `763d95c` code changes would undo a completed change.
- Adding a machine check over `TODO.md`; the roadmap stays a reviewed markdown file.
- Editing any other `TODO.md` item (dashboard, JSON `Optional` block, P3-30, P3-38(b), P3-42)
  or any other OpenSpec change/spec.
- Changing `CHANGELOG.md`'s existing `latency-baseline`/`decompose-exec` entries; only add a
  new entry for this sync.

## Decisions

### D1. Keep P3-40 open; an archive directory is not evidence of implementation

The archive's own `tasks.md` has **0 of 15** checked tasks, and its promised artifacts are
absent (`quality/latency-budget.tsv`, ADR 0039, `check_latency.py --budget`, release-bar FAIL,
injection test, `exec.supervisor.tick_jitter_us`). Marking P3-40 `[x]` would create a second
lie on top of the premature archive. The status tail will name the evidence and the restored
active change; the checkbox remains `[ ]`.

### D2. Restore the archived change verbatim

Move `openspec/changes/archive/2026-12-16-latency-budget/` to
`openspec/changes/latency-budget/` without editing its five files. `.openspec.yaml` keeps
`schema: spec-driven` and `created: 2026-12-13`; `tasks.md` keeps all 15 checkboxes unchecked.
This is a rename, not a rewrite: `openspec list --json` reports `latency-budget` in-progress
with `completedTasks: 0`, `totalTasks: 15`, and `openspec validate latency-budget --strict`
passes (verified in a scratch copy of `openspec/`).

### D3. Remove only the prematurely synced requirements from the main latency spec

The archive sync appended exactly five requirements to
`openspec/specs/quality/latency/spec.md` after the six original requirements. Remove the block
from `### Requirement: A budget is recorded per scenario` through the end of the file
(including its scenarios and the injection requirement) and keep the original measurement
requirements intact. Do not change the restored change's
`specs/quality/latency/spec.md` delta: its `## ADDED Requirements` will be applied to the main
spec only when `latency-budget` is implemented and archived for real. Verification: the
resulting main spec equals `git show 763d95c^:openspec/specs/quality/latency/spec.md`;
`openspec validate latency-budget --strict` still passes; `check_architecture_docs.py` facts
stay coherent after refresh.

### D4. `TODO.md` wording: precise state, preserved history, unchanged checkbox semantics

- **`decompose-exec`**: keep `[x]` and the outcome/ADR 0046 reference. Replace its closing
  follow-up sentence with the truthful remaining list: P3-30 (`hub/http_server.cpp`), P3-40 via
  the restored active `latency-budget` change (measurement half done in `latency-baseline`,
  budget half open), P3-42 quarantine hygiene, and the `nexigen-hub` dashboard (first TODO
  item). Do not duplicate the P3-40 details there.
- **`P3-40`**: keep `[ ]` and the original goal/plan prose (or keep it while replacing only the
  stale status tail). Replace the `**Статус 2026-12-13:** ... принадлежат изменению
  latency-budget.` tail with a 2026-12-16 status:
  `latency-baseline` закрыт (ADR 0038; five scenarios in `benchmarks/latency/`,
  `quality/latency.tsv`, `cmake/check_latency.py`, nightly job, report-only release-bar row);
  `latency-budget` был заархивирован 2026-12-16 без выполнения 15 задач (0/15), в дереве нет
  `quality/latency-budget.tsv`, ADR 0039, `--budget`/regression mode, injection и метрики
  `exec.supervisor.tick_jitter_us`; смена восстановлена в активные
  `openspec/changes/latency-budget/`, а преждевременно синхронизированные budget-требования
  убраны из main spec; P3-40 остаётся открытым и закрывается только после выполнения этой
  смены (план уточнён в её proposal: бюджет в `quality/latency-budget.tsv`, правило
  15 % **AND** 2σ, slack 25 %, 30-дневное окно, ADR 0039).
- Leave all other TODO entries byte-identical; `git diff TODO.md` must show only those two
  hunks.

### D5. Facts refresh and changelog

Moving one directory out of `archive/` lowers `archived_changes` 309 -> 308; deleting five
requirements/six scenarios from the main latency spec lowers `requirements` 1494 -> 1489 and
`scenarios` 4251 -> 4245; `capabilities` stays 196 (quality/latency remains), modules/headers/
source_cpp/adrs unchanged. Run `python3 cmake/check_architecture_docs.py --root . --write` to
update only the facts regions in `docs/architecture.md`, `docs/project-brief.md`,
`docs/project-overview.md`, `docs/project-overview-rus.md` and `README.md`; a second `--write`
must make no change and check mode must pass. Add one `## Unreleased — sync-todo-archive-status`
section to `CHANGELOG.md` recording the archive restore, spec sync reversal, TODO status update
and fact count changes; no ADR is added because no architectural/contract decision or code
behavior changes (the decisions are recorded here and in the restored change's existing
proposal/design).

## Risks / Trade-offs

- **Expectation mismatch: `latency-budget` was archived, now it is active again.** → The
  0/15 tasks and missing artifacts are the acceptance evidence; D1 records why closing P3-40
  would be false. Reviewers must not treat this as implementing the budget.
- **Main spec temporarily loses five requirements compared with HEAD.** → Those requirements
  describe unimplemented behavior; reverting the premature sync restores truth, and the
  restored active change owns the delta for the future archive. `check_traceability.py` binds
  capabilities, not requirements, so `quality/latency` remains bound to existing tests.
- **Facts drift after moving archive/spec.** → Run the generated writer and verify idempotence
  and check mode; do not hand-edit facts values.
- **Accidental TODO edits.** → Verify `git diff TODO.md` contains only the `decompose-exec`
  follow-up sentence and the P3-40 status tail; `P3-40` remains `[ ]` and all other open/closed
  states are unchanged.
- **`openspec validate` on restored change with delta spec.** → Verified in a scratch copy:
  after the move and main-spec block removal, `openspec validate latency-budget --strict`
  reports valid with 15 open tasks.

## Migration Plan

1. Verify the archive evidence and record it; ensure the tree is otherwise clean.
2. Move the archived `latency-budget` directory back to `openspec/changes/latency-budget/`;
   remove the five prematurely synced requirements from the main latency spec; validate both
   `latency-budget` and `sync-todo-archive-status` strictly.
3. Edit `TODO.md` (decompose-exec follow-up note, P3-40 status, keep P3-40 open; nothing else).
4. Refresh architecture facts via `--write`; add `CHANGELOG.md` entry; verify idempotence and
   all relevant static gates.
5. Archive `sync-todo-archive-status` (skip_specs) after review; confirm the only active change
   is `latency-budget` (0/15). No runtime or data migration; rollback is a single revert.
