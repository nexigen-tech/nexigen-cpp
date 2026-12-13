# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify`, `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree.

## 1. Baseline

- [x] 1.1 Record in the ADR draft: the 22 wide headers with their closures, the simulation table (group A 22→16, group B 16→12, the per-cut result), and the same list after the two groups. Verify each number with the closure report.
- [x] 1.2 List every caller of `settings.tracing` as a member (`git grep '\.tracing\b'`), so the accessor change has a known blast radius, and check whether `Settings` is copied anywhere that a `shared_ptr` member would affect.

## 2. Group A — mechanical (22 → 16)

- [x] 2.1 `app/command_line.hpp`: drop `app/app_settings.hpp`, forward-declare `struct Settings;`; verify the app suite and the CLI tests pass and the header's closure falls.
- [x] 2.2 `app/telemetry_layout.hpp`: drop `app/app_settings.hpp` and keep the reference parameters; verify the layout tests pass and the closure falls.
- [x] 2.3 `metrics/metrics_settings.hpp`: include `metrics/metric_provider_config.hpp` instead of `metric_provider.hpp`; verify the metrics settings tests pass and the closure falls.
- [x] 2.4 `logging/file_logger.hpp`: drop `logging/concepts/logger_concept.hpp`; verify the logging suite and the file-policy example pass and the closure falls.
- [x] 2.5 Run the closure check and verify the wide count is 16; record it.

## 3. Group B — structural (16 → 13)

- [x] 3.1 `hw/can/com/can_receiver.hpp` and `can_transmitter.hpp`: drop `com/event/event_producer.hpp` and forward-declare the constrained `EventProducer` template (the adapters already hold producer pointers); verify the CAN e2e, the bridge tests and the capture tests pass, and both headers fall below 50.
- [x] 3.2 `logging/iceoryx2_logger.hpp`: composition of `detail::LoggerCore<...>` cannot remove the edge — the logger is a header-only class template, so constructing and calling the core needs its complete type for every instantiation, and a type-erased core would dispatch on the producer hot path. Record the measured blocker and the deferred redesign in the ADR, keep inheritance, and verify the logging suite passes.
- [x] 3.3 `app/app_settings.hpp`: expose `tracing` through `const tracing::Settings& tracing() const` backed by `shared_ptr<const tracing::Settings>`, move the parse/serialize sites to `app/app_settings.cpp`, and update every caller found in 1.2; verify the app settings tests (aggregate, worst status, serialization), the app suite and the examples pass.
- [x] 3.4 Run the closure check and record the achieved wide count: 13 (group A 22→16, CAN 16→14, settings 14→13; the logger stays at 64 pending the redesign the ADR records).

## 4. Measure, budget, verify

- [x] 4.1 Lower `header_closure_over_50` to the achieved value (13) and set its target to 13 in `quality/build-budget.tsv`; verify the budget gate passes and fails when a header crosses back above 50.
- [x] 4.2 Run the allocation trap, the TSC and producer latency gates in a Release tree; verify they pass with the CAN and settings changes.
- [x] 4.3 Build and test the installed package in both COM and non-COM configurations; verify `tests/packaging/smoke_test.sh` passes and the public header count is unchanged.

## 5. Record and close

- [x] 5.1 Write the ADR (next free number) with the two groups, the per-cut measurements, the settings accessor decision (shared immutable storage, copy semantics, `set_tracing`), the logger composition blocker and the deferred redesign, and the remaining 13 headers with the reason they stop here; verify the ADR names the gates so the traceability check accepts it.
- [x] 5.2 Update `CHANGELOG.md` (the `settings.tracing()` source change and the CAN adapter ownership change), `docs/agents/architecture-rules.md` (a settings aggregate may expose a subsystem through an accessor over opaque storage; a value member needs a storage decision before it is added to an aggregate), and `GLOSSARY.md` if the settings description changes; run `cmake/check_vocabulary.py`.
- [x] 5.3 Run `openspec validate narrow-wide-headers --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage`, `--tier coverage-com` and `tests/packaging/smoke_test.sh`; verify all green and the coverage floors hold.

## Workflow follow-up

- Archive the change after review; archiving syncs the modified `app/settings` requirement.
- The `logging/iceoryx2_logger.hpp` cut needs a redesigned, non-template logging core (runtime capacities or a pimpl transport); it is a separate programme, not header hygiene.
- Open `narrow-policies-and-synchro` only if a lower closure target is later required; it needs an object-graph design, not header hygiene.
