# Proposal

## Why

An audit of `TODO.md` against the OpenSpec archives on 2026-12-16 found two different kinds of
drift behind the same symptom (`P3-40` and the `decompose-exec` note not matching the archive):

- **`decompose-exec` is genuinely done.** It was archived on 2026-12-16 as
  `openspec/changes/archive/2026-12-16-decompose-exec/`, all 24 tasks are `[x]`, the
  implementation is in commit `763d95c` (`nexigen_exec` INTERFACE umbrella over three exported
  sub-area STATIC targets, out-of-line `ExecutionStateTracker`, split manifest/launch units,
  `telemetry_core.hpp` closure 7, `application_supervision.hpp`), ADR 0046 records the decisions,
  and the tree facts match (32 targets in 19 modules, 68 edges, 612 headers = 567 public + 45
  detail, 247 `src/` `.cpp`). `TODO.md` already has the `[x]` entry, but its closing sentence
  still lumps `P3-40` into a vague "latency/hygiene" follow-up without saying that the
  `latency-budget` archive is premature.
- **`latency-budget` was archived before it was implemented.** Commit `763d95c` moved
  `openspec/changes/latency-budget/` into `openspec/changes/archive/2026-12-16-latency-budget/`,
  but **all 15 tasks are still `[ ]`** and the tree has no `quality/latency-budget.tsv`, no
  `docs/adr/0039-latency-budget.md`, no budget/regression mode in `cmake/check_latency.py`
  (`--budget` and its self-test cases do not exist), no benchmark delay injection and no
  `exec.supervisor.tick_jitter_us` metric; `cmake/release_bar.py` is still report-only. The
  archive nevertheless synced the change's five budget requirements into
  `openspec/specs/quality/latency/spec.md`, so the main spec now promises a failing budget gate
  that does not exist. `TODO.md` still has `P3-40` as `[ ]` with a stale tail saying the
  remaining work "belongs to `latency-budget`" as if that change were still pending.

Marking `P3-40` `[x]` because an archive directory exists would be false — the archived tasks
prove the opposite — and deleting the stale status would hide a real gap. The honest cleanup is
to restore the unimplemented change from the archive, undo the premature main-spec sync, and
make `TODO.md` state exactly what is done and what remains open.

## What Changes

- **Restore `latency-budget` to active, unchanged.** Move
  `openspec/changes/archive/2026-12-16-latency-budget/` back to
  `openspec/changes/latency-budget/` preserving `proposal.md`, `design.md`, `tasks.md`
  (all 15 tasks `[ ]`), `specs/quality/latency/spec.md` and `.openspec.yaml` (`created:
  2026-12-13`). `openspec list` shows it in-progress with 0/15 tasks and
  `openspec validate latency-budget --strict` passes.
- **Undo the premature spec sync.** Delete the five budget requirements appended to
  `openspec/specs/quality/latency/spec.md` by the archive (`### Requirement: A budget is
  recorded per scenario` through `### Requirement: The rule is proven by injection`), restoring
  the pre-archive six-requirement measurement spec. Do not edit the restored change's delta
  spec; its `## ADDED Requirements` remain the planned budget contract and can be archived for
  real when the tasks are implemented.
- **Synchronize `TODO.md` truthfully.**
  - Keep `P3-40` as `[ ]` and replace its stale `Статус 2026-12-13` tail with the measured
    2026-12-16 status: `latency-baseline` closed the measurement half (ADR 0038; five pinned
    scenarios, `quality/latency.tsv`, checker, nightly job, report-only release-bar row);
    `latency-budget` was archived prematurely with 0/15 tasks and no budget artifacts, so it has
    been restored to active `openspec/changes/latency-budget/`; list the remaining concrete
    artifacts (budget file, budget/regression rules, injection proof, metric/ADR 0039,
    TODO/CHANGELOG/docs close-out) and note the restored proposal's refinements (budget in
    `quality/latency-budget.tsv`, 15 % **AND** 2σ rule, 25 % starting slack, 30-day window).
  - Keep the `decompose-exec` `[x]` entry and outcome; update only its closing follow-up note so
    it names the real remaining items (P3-30, P3-40 via the restored active `latency-budget`,
    P3-42, dashboard) without implying the archive closed P3-40.
  - Leave every other `TODO.md` item untouched (dashboard, JSON `Optional` note, P3-30,
    P3-38(b), P3-42).
- **Refresh generated facts and changelog.** Moving one change out of `archive/` and removing
  five requirements/six scenarios from the main latency spec changes the generated facts
  (`requirements 1494 -> 1489`, `scenarios 4251 -> 4245`, `archived_changes 309 -> 308`;
  capabilities stay 196; headers/modules/adrs unchanged). Run
  `python3 cmake/check_architecture_docs.py --root . --write` to update only the facts regions
  in the four architecture documents and `README.md`, and add a `CHANGELOG.md` entry recording
  the roadmap/archive correction.

No code, runtime behavior, public API, gate implementation or OpenSpec capability is changed.
`latency-budget` stays unimplemented and `P3-40` stays open; this change only makes the roadmap,
archives and synced spec tell the truth about that state.

## Capabilities

None. This is a roadmap/archive/spec-sync correction with no product behavior change;
`.openspec.yaml` sets `skip_specs: true`. (The restored `latency-budget` change keeps its own
`quality/latency` delta spec for when it is actually implemented.)

## Impact

- **Files:** `TODO.md`, `openspec/changes/archive/2026-12-16-latency-budget/` moved to
  `openspec/changes/latency-budget/` (five files, no content changes),
  `openspec/specs/quality/latency/spec.md` (remove five prematurely synced requirements),
  generated facts regions in `docs/architecture.md`, `docs/project-brief.md`,
  `docs/project-overview.md`, `docs/project-overview-rus.md` and `README.md`,
  `CHANGELOG.md`.
- **Gates:** `cmake/check_architecture_docs.py --root .` (facts parity),
  `cmake/check_traceability.py` (capability bindings), `cmake/check_vocabulary.py`,
  `openspec validate latency-budget --strict`; no code gate source or runtime test changes.
- **Performance / latency / memory:** none; no compiled or installed artifact changes.
- **Risk:** someone expecting `P3-40` closed because `latency-budget` was archived will see it
  deliberately kept open; the evidence in the proposal/design (`0/15` tasks and absent budget
  files) is the acceptance criterion.
