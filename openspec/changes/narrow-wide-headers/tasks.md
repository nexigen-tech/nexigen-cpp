# Tasks

Build and test with `-j 64` (`scripts/build.sh <build-dir...>`). "All trees" means
`build-verify`, `build-release-com`, `build-asan-com`, `build-tsan-com`,
`build-verify-clang`, and one `NEXIGEN_ENABLE_COM=OFF` tree.

## 1. Baseline

- [ ] 1.1 Record in the ADR draft: the 22 wide headers with their closures, the simulation table (group A 22→16, group B 16→12, the per-cut result), and the same list after the two groups. Verify each number with the closure report.
- [ ] 1.2 List every caller of `settings.tracing` as a member (`git grep '\.tracing\b'`), so the accessor change has a known blast radius, and check whether `Settings` is copied anywhere that a `shared_ptr` member would affect.

## 2. Group A — mechanical (22 → 16)

- [ ] 2.1 `app/command_line.hpp`: drop `app/app_settings.hpp`, forward-declare `struct Settings;`; verify the app suite and the CLI tests pass and the header's closure falls.
- [ ] 2.2 `app/telemetry_layout.hpp`: drop `app/app_settings.hpp` and keep the reference parameters; verify the layout tests pass and the closure falls.
- [ ] 2.3 `metrics/metrics_settings.hpp`: include `metrics/metric_provider_config.hpp` instead of `metric_provider.hpp`; verify the metrics settings tests pass and the closure falls.
- [ ] 2.4 `logging/file_logger.hpp`: drop `logging/concepts/logger_concept.hpp`; verify the logging suite and the file-policy example pass and the closure falls.
- [ ] 2.5 Run the closure check and verify the wide count is 16; record it.

## 3. Group B — structural (16 → 12)

- [ ] 3.1 `hw/can/com/can_receiver.hpp` and `can_transmitter.hpp`: replace the by-value `std::optional<com::EventProducer<T>>` with an opaque member and forward-declare the template; define the destructor/attach path where the producer is complete; verify the CAN e2e, the bridge tests and the capture tests pass, and both headers fall below 50.
- [ ] 3.2 `logging/iceoryx2_logger.hpp`: switch from inheritance to composition of `detail::LoggerCore<...>` with forwarded methods; verify the logging suite, the allocation trap and the producer latency gate pass; if the latency gate regresses, take the recorded fallback (narrow `logger_core.hpp`) and note it in the ADR.
- [ ] 3.3 `app/app_settings.hpp`: expose `tracing` through `const tracing::Settings& tracing() const` backed by `shared_ptr<const tracing::Settings>`, move the parse/serialize sites to `app/app_settings.cpp`, and update every caller found in 1.2; verify the app settings tests (aggregate, worst status, serialization), the app suite and the examples pass.
- [ ] 3.4 Run the closure check and verify the wide count is 12; if it is not, record the achieved value and stop to re-scope rather than forcing edits.

## 4. Measure, budget, verify

- [ ] 4.1 Lower `header_closure_over_50` to the achieved value (expected 12) in `quality/build-budget.tsv`; verify the budget gate passes and fails when a header crosses back above 50.
- [ ] 4.2 Run the allocation trap, the TSC and producer latency gates in a Release tree; verify they pass with the logger and CAN changes.
- [ ] 4.3 Build and test the installed package in both COM and non-COM configurations; verify `tests/packaging/smoke_test.sh` passes and the public header count is unchanged.

## 5. Record and close

- [ ] 5.1 Write the ADR (next free number) with the two groups, the per-cut measurements, the settings accessor decision (shared immutable storage, copy semantics), the logger composition and its latency result, and the remaining 12 headers with the reason they stop here; verify the ADR names the gates so the traceability check accepts it.
- [ ] 5.2 Update `CHANGELOG.md` (the `settings.tracing()` source change and the CAN adapter ownership change), `docs/agents/architecture-rules.md` (a settings aggregate may expose a subsystem through an accessor over opaque storage; a value member needs a storage decision before it is added to an aggregate), and `GLOSSARY.md` if the settings description changes; run `cmake/check_vocabulary.py`.
- [ ] 5.3 Run `openspec validate narrow-wide-headers --strict`, `scripts/run-quality-gates.sh`, `scripts/validate.sh --tier coverage`, `--tier coverage-com` and `tests/packaging/smoke_test.sh`; verify all green and the coverage floors hold.

## Workflow follow-up

- Archive the change after review; archiving syncs the modified `app/settings` requirement.
- Open `narrow-policies-and-synchro` only if a lower closure target is later required; it needs an object-graph design, not header hygiene.
