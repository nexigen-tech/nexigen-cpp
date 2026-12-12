# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify` (Debug), `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and the COM tree is the relevant one for this change.

## 1. Baseline, classification and gate

- [ ] 1.1 Record the baseline in the ADR draft (standalone time, closure and includer count for `pubsub/error`, `pubsub/timestamp_domain`, `pubsub/transport_header`, `event/event_id`, `error_mapping`, `pubsub/publisher`, `event/event_channel`, plus the `iox2` 0.68 s and `nlohmann` 0.85 s reference costs); verify each row reproduces within ±10 %.
- [ ] 1.2 Create `cmake/com-groups.tsv` with a row for every header under
  `include/nexigen/com/` (vocabulary or transport) and implement the check (vocabulary may not
  include `iox2/iceoryx2.hpp` or `nlohmann/json.hpp`; an unlisted header fails); verify the
  self-test passes and the gate fails on a synthetic vocabulary header that includes the
  transport.
- [ ] 1.3 Seed `cmake/com-vocabulary-baseline.tsv` with the 22 JSON-carrying vocabulary
  headers (dated, shrink-only) so the gate is green from its first commit; verify it fails when
  a row is deleted or a new include is added.

## 2. Vocabulary migration, batch 1: identifiers and outcomes

- [ ] 2.1 Compile `com/pubsub/safe_id.hpp`, `service_naming.hpp`, `loss_reason.hpp`,
  `publish_outcome.hpp` (and the other non-template plain headers from the same family) into
  `src/com/pubsub/*.cpp`; verify their headers declare only, the `com` suite passes and their
  standalone time is ≤ 0.15 s.
- [ ] 2.2 Check the shape of `event/event_id.hpp`; if the wrapped transport type is not a stored member, move construction into `src/com/event/event_id.cpp` and drop the `iox2` include (target ≤ 0.10 s); if it is a member, keep the header in the transport group with a recorded reason and adjust the ADR target; verify the event-id tests pass either way.

## 3. Vocabulary migration, batch 2: error, status and time

- [ ] 3.1 Move the `to_json`/`from_json` definitions of `com/pubsub/error.hpp` (0.87 s) and
  `com/error_mapping.hpp` (1.17 s) into compiled units, leaving declarations plus
  `json_fwd.hpp`; verify both are ≤ 0.2 s standalone, the JSON round trip is byte-identical,
  and the ~42 includers still compile.
- [ ] 3.2 Do the same for `pubsub/timestamp_domain.hpp` (0.91 s), `pubsub/transport_header.hpp`
  (0.94 s) and `event/event_time.hpp`; verify ≤ 0.2 s and identical JSON output.
- [ ] 3.3 Compile the remaining plain headers (from the 9-header set) whose bodies are inline;
  verify `com` header LOC drops toward 9 400 and the baseline file loses a row per migrated
  header.

## 4. Transport budget and records

- [ ] 4.1 Add the largest transport headers (`pubsub/publisher`, `event/event_channel`,
  `pubsub/subscriber`, `field/field`, `event/event_producer`) to
  `cmake/header-closure-budget.tsv` with their current closures; verify the gate passes and
  fails when one grows.
- [ ] 4.2 Verify `cmake/com-vocabulary-baseline.tsv` is empty (only its header/ceiling line)
  and that a re-added include fails the check.
- [ ] 4.3 Re-measure and record before/after in the ADR, including the statement that transport
  templates keep their cost by necessity; verify the ADR names the gate so the traceability
  check accepts it.
- [ ] 4.4 Update `docs/agents/architecture-rules.md` (vocabulary vs transport dependency rule),
  `docs/agents/quality-gates.md` (new gate row), `GLOSSARY.md` / `GLOSSARY_RUS.md`; run
  `cmake/check_vocabulary.py` and verify it passes.

## 5. Close

- [ ] 5.1 Run `openspec validate com-compiled-units --strict`, `scripts/run-quality-gates.sh`,
  `scripts/validate.sh --tier coverage` and `tests/packaging/smoke_test.sh`; verify all green,
  the coverage floors hold (new `src/com/**` units are covered by the existing suite) and the
  `public_headers` / `header_ratio` ceilings in `quality/build-budget.tsv` are unchanged or
  lowered.

## Workflow follow-up

- Archive the change after review (`openspec archive com-compiled-units`); archiving syncs
  `com/compiled-units` into `openspec/specs/`.
- Consider the same out-of-line JSON pattern for `contracts` payloads in a separate change.
