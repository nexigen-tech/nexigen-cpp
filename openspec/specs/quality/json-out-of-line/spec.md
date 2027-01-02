# quality/json-out-of-line Specification

## Purpose

Defines the module-wide rule for out-of-line JSON: a public header declares its pair and never
pulls the parser, the definition compiles in the module's library, progress is tracked by a
metric that moves per converted header, and the reachable floor of the approach is stated.

## Requirements

### Requirement: A public header of any module declares JSON without the parser

A public header that provides `to_json`/`from_json` for a non-template type SHALL declare them
with a forward-declared JSON type and SHALL NOT include `nlohmann/json.hpp` directly. The
definitions SHALL live in a compiled unit of the header's module. A converted header SHALL not
reach the parser through a project header owned by its own conversion wave.

#### Scenario: A converted header leaves the direct carrier set

- **WHEN** a module converts one of its non-template pairs
- **THEN** the header declares with `json_fwd`, stops including the parser directly and
  `json_direct_carriers` drops by one; it is added to the JSON-free list once its project closure
  is parser-free, which may be a later wave when only a later module's carrier remains

#### Scenario: The consumer still links

- **WHEN** a consumer calls the pair on the converted type
- **THEN** it compiles against the header and resolves the definition from the module library

#### Scenario: A header-only module becomes compiled

- **WHEN** a module that was header-only needs to host definitions
- **THEN** it gains a compiled library, as `core` did, and its rank and include interface do not change

### Requirement: The definition is compiled, not moved into a companion header

A JSON definition SHALL NOT be moved into a separate `*_json.hpp` companion that consumers must
include. The definition SHALL be visible to the linker through the module library.

#### Scenario: No companion header appears

- **WHEN** the converted headers are inspected
- **THEN** no new public header was added to host a JSON definition

#### Scenario: The share cannot be lowered without helping a consumer

- **WHEN** a change lowers `json_reach_share` by moving a definition into a companion header that no consumer includes
- **THEN** the change is rejected in review, because the metric would improve without a consumer's build improving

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
