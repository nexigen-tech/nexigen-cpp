## ADDED Requirements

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
- **THEN** `json_direct_carriers` is lowered from 16 to the measured 8 and `json_reach_share` from 7.9 % to the measured 1.8 %, both citing the wave ADR, while the remaining keepers and reachable count are recorded in that ADR
