# Spec Delta

## MODIFIED Requirements

### Requirement: Progress is tracked by direct carriers

The repository SHALL record `json_direct_carriers` — the number of public headers that include `nlohmann/json.hpp` directly — with a shrink-only ceiling, monotonicity and a target equal to the measured non-convertible floor without a date. The value SHALL drop in the same change that converts headers.

#### Scenario: A wave lowers the count

- **WHEN** a wave converts a module's pairs
- **THEN** the ceiling is lowered to the measured count in the same change

#### Scenario: A new direct carrier fails

- **WHEN** a public header adds a direct parser include and the count exceeds the ceiling
- **THEN** the budget check fails and names the count and the ceiling

### Requirement: The reachable floor of the approach is recorded

The share target SHALL reflect what the out-of-line pairs can reach; the value that would require a different program (compiled parsing out of `json_field`, the settings loaders and the other non-convertible carriers) SHALL be recorded with the reason, not carried as a date.

#### Scenario: The target matches the floor

- **WHEN** the budget file is read
- **THEN** `json_reach_share` targets the measured floor of this program, and the ADR records both the earlier ambition that the pair program now meets and the parser program that would be needed to go below the floor

#### Scenario: Waves are named

- **WHEN** the program's follow-ups are read in `TODO.md`
- **THEN** each wave names its modules, its converted count and its measured carrier delta

### Requirement: Inline diagnostic JSON delegates to compiled definitions

A public header that defines a `to_json` template or diagnostic JSON helper SHALL include only `nlohmann/json_fwd.hpp` and delegate construction to a non-template helper compiled in the owning module's existing library unit, without adding a public header, support header, or new source file. Factory-bound live handles SHALL keep `to_json` and deliberately omit `from_json`.

#### Scenario: Template JSON stays parser-free

- **WHEN** `tracing/tracer.hpp`, `tracing/scoped_span.hpp`, `tracing/composite_trace_sink.hpp`, `tracing/span_record.hpp`, `metrics/metric_record.hpp` or `metrics/instrument_helpers.hpp` is inspected
- **THEN** it includes `nlohmann/json_fwd.hpp`, not `nlohmann/json.hpp`, and its ADL JSON template or helper delegates to a compiled definition while producing byte-identical JSON

#### Scenario: Newly parser-free headers are enforced

- **WHEN** the wave lands
- **THEN** `cmake/json-free-headers.txt` names every newly parser-free public header and `check_json_free.py` passes with no stale entries

#### Scenario: The non-convertible floor is recorded

- **WHEN** `quality/build-budget.tsv` is read after the wave
- **THEN** `json_direct_carriers` is lowered from 16 to the measured 6 and `json_reach_share` from 7.9 % to the measured 1.5 %, both citing the recorded ADRs, while the remaining keepers and reachable count are recorded there
