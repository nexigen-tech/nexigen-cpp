# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree. The packaging self-containment
test and the full suite are the behavior oracle.

## 1. Budget and list

- [ ] 1.1 Add the `public_headers` metric (installed header count) to `cmake/check_build_budget.py` and `quality/build-budget.tsv` with today's values (`public_headers` 721, `header_ratio` 1.732) as ceilings; verify the gate passes and fails when a header is added to a public file set without lowering/raising the ceiling deliberately.
- [ ] 1.2 Add `cmake/public-surface.tsv` (`header<TAB>reason<TAB>deadline`) and the check mode that walks the installed public set, applies the signature rule where it can be decided statically (type appears in a public declaration), and requires a row for the rest; verify an unlisted header fails and an expired row fails.
- [ ] 1.3 After `custom-policy-definitions` is archived, verify `openspec/specs/app/compile-surface/spec.md` names `nexigen/app/detail/application_impl_definitions.hpp`, no longer names the deleted public wrapper, and every header path it names exists under `include/`.

## 2. Pilot: metrics (9 promotions + 2 with tests)

- [ ] 2.1 Classify `metrics/layout.hpp`, `seq_lock_bank.hpp`, `registry_slot.hpp`, `thread_slot.hpp`, `sharded_scalar.hpp`, `welford.hpp`, `probes.hpp`, `instrument_helpers.hpp`, `instrument_facade.hpp` by the ADR 0020 rules and record the decision per header in the ADR draft; verify the classification is reviewed before any move.
- [ ] 2.2 Demote the member/body-only headers (expect `layout`, `seq_lock_bank`, `registry_slot`, `thread_slot`, `sharded_scalar`, `welford`, `probes`) by pairing each move with an opaque member or a definition moved to `src/metrics/`; verify `metrics/meter.hpp` compiles, its closure drops, and the producer allocation-trap, latency and metrics suites pass.
- [ ] 2.3 Verify `metrics/meter.hpp` standalone time is at most 2.0 s (today 3.02 s) and the installed public set lost the demoted headers; record both numbers.

## 3. Remaining modules

- [ ] 3.1 `logging` (21 promotions): classify and demote with the same two patterns (`rotation_scratch`, `spam_shard_state`, `async_worker`, `producer`, `console_sink`, `file_sink`, …), keeping `format_param`, `fixed_text`, `arg_pack` only if they appear in signatures; verify logging tests, the allocation trap and the latency suite pass.
- [ ] 3.2 `com` (4), `tracing` (6), `chrono` (5), `synchro` (2), `hw` (1), `exec` (1): classify and demote; `core` (3) stays public as cross-module vocabulary. Verify all trees build and the com/tracing/chrono/synchro suites pass.
- [ ] 3.3 `app` (5, excluding the custom-policy pair): classify after `custom-policy-definitions` lands, since two of the five leave with that change; verify the app suite and examples pass.

## 4. Close

- [ ] 4.1 Lower the ceilings to the achieved values (`header_ratio` ≤ 1.60, `public_headers` ≤ 700 or lower as measured) and verify the gate passes with no `public-surface.tsv` row outside a documented exception.
- [ ] 4.2 Write the ADR (next free number after 0020) with the classification table, the demotion patterns, the budget, and the decision that promotion requires a signature; verify the ADR names the gate so the traceability check accepts it.
- [ ] 4.3 Update `CHANGELOG.md` with every demoted header path (old public path → `detail/` path), `docs/agents/architecture-rules.md` (promotion rule), `GLOSSARY.md` / `GLOSSARY_RUS.md` (public surface, demotion), and run `cmake/check_vocabulary.py`; verify it passes.
- [ ] 4.4 Run `openspec validate public-surface-consolidation --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green, the coverage floors hold, and the installed tree still compiles header by header.

## Workflow follow-up

- Archive the change after review (`openspec archive public-surface-consolidation`); archiving syncs `quality/public-surface` into `openspec/specs/`.
- Revisit the opaque instrument handle question with the pilot numbers.
