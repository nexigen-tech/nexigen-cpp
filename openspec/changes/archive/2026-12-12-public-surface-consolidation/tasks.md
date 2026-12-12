# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. The packaging self-containment
test and the full suite are the behavior oracle.

## 1. Budget and verification

- [x] 1.1 The `public_headers` metric already exists (added by `shim-removal`); record today's measured ceilings (`public_headers` 566, `header_ratio` 1.726) in `quality/build-budget.tsv` and verify the gate passes and fails when a header is added to a public file set without lowering the ceiling deliberately.
- [x] 1.2 After `custom-policy-definitions` is archived, verify `openspec/specs/app/compile-surface/spec.md` names `nexigen/app/detail/application_impl_definitions.hpp`, no longer prescribes the deleted public wrapper, and every header path it names as existing exists under `include/`.

## 2. Pilot: metrics (9 promotions + 2 with tests)

- [x] 2.1 Classify `metrics/layout.hpp`, `seq_lock_bank.hpp`, `registry_slot.hpp`, `thread_slot.hpp`, `sharded_scalar.hpp`, `welford.hpp`, `probes.hpp`, `instrument_helpers.hpp`, `instrument_facade.hpp` by the ADR 0020 rules and record the decision per header in the ADR draft; verify the classification is reviewed before any move.
- [x] 2.2 Demote the reviewed set (`layout`, `registry_slot`, `probes`) by moving the compile-time `static_assert`s to a metrics compiled unit and the private slot descriptor behind an opaque pointer; keep `seq_lock_bank`, `sharded_scalar`, `instrument_facade` under rule 5 and `thread_slot`, `welford`, `instrument_helpers` as documented hot-path/template exceptions listed later in `public-surface.tsv`; verify `metrics/meter.hpp` compiles, its closure drops, and the producer allocation-trap, latency and metrics suites pass.
- [x] 2.3 Verify `metrics/meter.hpp` shows no compile-time regression and the installed public set lost the three demoted headers; record the closure drop and the measured before/after time. The acceptance is `after ≤ 0.98 × before` and closure strictly lower; the absolute 2.0 s figure from the proposal was host-relative and is recorded, not used as the gate. Measured: closure 38 → 36, compile 6.06 s → 5.90 s (min of 3); installed public set 566 → 563.

## 3. Remaining modules

- [x] 3.1 `logging` (21 promotions): classify and demote with the same two patterns (`rotation_scratch`, `spam_shard_state`, `async_worker`, `producer`, `console_sink`, `file_sink`, …), keeping `format_param`, `fixed_text`, `arg_pack` only if they appear in signatures; verify logging tests, the allocation trap and the latency suite pass. Outcome: `affinity` deleted (core shim), `bounded_sink` merged into `arg_pack`, `rotation_scratch` merged into `rotation`; the other 18 stay public under rule 5/hot-path exceptions (recorded in ADR 0023).
- [x] 3.2 `com` (4), `tracing` (6), `chrono` (5), `synchro` (2), `hw` (1), `exec` (1): classify and demote; `core` (3) stays public as cross-module vocabulary. Verify all trees build and the com/tracing/chrono/synchro suites pass. Outcome: `chrono/affinity` deleted, `chrono/log_binding` merged, `chrono/kalman2` demoted with opaque publisher members, `tracing/attribute_format` demoted by moving `ChromeTraceSink::on_event` to `src/tracing/`; the rest stay public under the documented exceptions.
- [x] 3.3 `app` (5, excluding the custom-policy pair): classify after `custom-policy-definitions` lands, since two of the five leave with that change; verify the app suite and examples pass. Outcome: all five stay public — `application_ports`, `bootstrap_diagnostics`, `diagnostic_forwarder` are public template/signature use, and `embedded_time_base`, `sigpipe_guard` are part of the installed definitions-support chain (demoting them would widen the two-header packaging exception).

## 4. Close

- [x] 4.1 Add `cmake/public-surface.tsv` (`header<TAB>module<TAB>reason<TAB>deadline`) and the check mode that walks the installed public set, applies the signature rule where it can be decided statically (type appears in a public declaration), and requires a row for the rest; verify an unlisted header fails and an expired row fails, and that the tree is green with only documented exceptions listed.
- [x] 4.2 Lower the ceilings to the achieved values (`header_ratio` < 1.70, `public_headers` at or below 556 — at least 10 demotions from the 566 baseline — as measured) and verify the gate passes with no `public-surface.tsv` row outside a documented exception.
- [x] 4.3 Write the ADR (next free number after 0022) with the classification table, the demotion patterns, the budget, and the decision that promotion requires a signature; verify the ADR names the gate so the traceability check accepts it.
- [x] 4.4 Update `CHANGELOG.md` with every demoted header path (old public path → `detail/` path), `docs/agents/architecture-rules.md` (promotion rule), `GLOSSARY.md` / `GLOSSARY_RUS.md` (public surface, demotion), and run `cmake/check_vocabulary.py`; verify it passes.
- [x] 4.5 Run `openspec validate public-surface-consolidation --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green, the coverage floors hold, and the installed tree still compiles header by header.

## Workflow follow-up

- Archive the change after review (`openspec archive public-surface-consolidation`); archiving syncs `quality/public-surface` into `openspec/specs/`.
- Revisit the opaque instrument handle question with the pilot numbers.
