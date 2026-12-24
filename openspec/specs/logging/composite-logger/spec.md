# logging/composite-logger Specification

## Purpose

Provides `CompositeLogger<Loggers...>`: a variadic, template-composed fan-out logger that forwards each record to any number of heterogeneous sinks with zero virtual dispatch, while exposing compile-time and runtime access to the individual sub-loggers for configuration.

## Requirements

### Requirement: Virtual-free fan-out composition

`CompositeLogger<Loggers...>` accepts zero or more `concepts::Logger` types, stores them
in `nexigen::core::sink_pack::Fanout<Loggers...>` without virtual dispatch, and invokes
each member's `log`/convenience method via C++23 fold expressions, forwarding args
unchanged. Index/type access, iteration and pack size come from it. It SHALL satisfy
`concepts::Logger`, including nested, returning `void`. `flush()` SHALL visit every
member without short-circuiting, returning the first failure.

#### Scenario: Every sink receives every accepted record

- **WHEN** a `CompositeLogger<ConsoleLogger, FileLogger>` at level `Info` is called with `warning("retry {}", 3)`
- **THEN** both sub-loggers receive a record whose rendered message is `retry 3` and each applies its own level filter and sink behavior

#### Scenario: No virtual dispatch exists

- **WHEN** the composite's hot path is compiled in Release
- **THEN** no virtual table lookup appears in the generated code for forwarding (all calls are statically resolved)

#### Scenario: Shared non-polymorphic pack supplies member plumbing

- **WHEN** the composite's member access, ordered iteration or static `size` is used
- **THEN** it resolves through `core::sink_pack::Fanout`, the same pack used by the metrics/tracing/chrono composites, with no virtual table or runtime dispatch added

#### Scenario: Composite of composites works

- **WHEN** a `CompositeLogger` is nested inside another `CompositeLogger`
- **THEN** the outer type still satisfies `concepts::Logger` and fan-out reaches all leaves

#### Scenario: Flush keeps the first failure

- **WHEN** `flush()` visits a member that fails and then a member that succeeds
- **THEN** every member is still flushed and the composite returns the first member's failure

### Requirement: Level control propagation

`set_level` on a `CompositeLogger` SHALL store the level in its own relaxed atomic control and propagate it to every sub-logger so a single call re-thresholds the whole tree; `level()` SHALL report the composite's own stored level. Sub-logger-specific level control via the accessors below SHALL remain available and SHALL take effect through the sub-logger's own filter.

#### Scenario: One call moves the whole tree

- **WHEN** `set_level(LogLevel::Error)` is called on a composite of two async loggers
- **THEN** `level()` reports `Error` on the composite and both sub-loggers afterward filter below `Error`

#### Scenario: Composite short-circuit matches its own level

- **WHEN** a call below the composite's active level is issued
- **THEN** it returns immediately without invoking any sub-logger's formatting or enqueue path (bounded ≈ per-member relaxed loads, no ring traffic)

### Requirement: Sub-logger access by index and by type

`CompositeLogger` SHALL provide `get<Index>()` and `get<LoggerType>()` returning references to the corresponding stored sub-loggers, usable at compile time in constant expressions where the composite is `constexpr`, and at runtime for configuration. Requesting an index out of range or a type not present SHALL be a compile-time error, not a runtime failure.

#### Scenario: Type-based reconfiguration

- **WHEN** `composite.get<FileLogger>().set_level(LogLevel::Fatal)` is called and the composite remains at `Info`
- **THEN** `Info` records fan out but only `Fatal` records pass the file sink, while the console sink still accepts `Info`

#### Scenario: Invalid access rejected at compile time

- **WHEN** `get<NullLogger>()` is requested on a composite that does not contain a `NullLogger`, or an index beyond the pack size is used
- **THEN** the program fails to compile with a diagnosable error

#### Scenario: Empty composite is valid

- **WHEN** `CompositeLogger<>` (no members) is instantiated and logged through
- **THEN** it satisfies `concepts::Logger`, every record call returns normally with no effect, and nothing is emitted anywhere

### Requirement: Composite logger diagnostic string

`CompositeLogger<...>` SHALL provide a cold-path `std::string to_string() const` (plus free `to_string(const CompositeLogger&)`) reporting the composite's own level and member count, and embedding each member's own `to_string()` representation — a complete tree dump assembled without touching any hot-path state beyond snapshot queries.

#### Scenario: Tree dump nests member dumps

- **WHEN** `to_string()` is called on a `CompositeLogger<ConsoleLogger, FileLogger>` at level `Info`
- **THEN** the returned string names `info`, member count 2, and contains the console and file loggers' own diagnostic text

### Requirement: Runnable composite logger example

The project SHALL provide an `ex_composite_logger` executable that composes `ConsoleLogger<>`, `FileLogger<>`, and `NullLogger` in a `CompositeLogger`, initializes the two active sinks, logs from multiple `std::jthread` producers without virtual dispatch, performs one unified flush, prints diagnostics, and exits 0.

#### Scenario: Heterogeneous sinks receive the same record

- **WHEN** the example logs an accepted record through the composite and flushes
- **THEN** the console sink and the file sink each emit the record, the null sink contributes no output, and initialization and flush report success

#### Scenario: Global level control fans out

- **WHEN** `set_level()` is called once on the composite
- **THEN** the composite and every member report the new threshold, and records below it reach no sink

#### Scenario: Per-sink configuration stays independent

- **WHEN** the file sink is raised to `Warning` through `get<FileLogger<>>()` while the composite and console remain at `Info`
- **THEN** an `Info` record appears on the console but not in the file, while a `Warning` record reaches both

#### Scenario: Both accessor forms address the same sink

- **WHEN** the example configures a sink through `get<LoggerType>()` and reads it back through `get<Index>()`
- **THEN** both references address the same stored logger instance and observe the same level

#### Scenario: Composite diagnostics render

- **WHEN** the example prints the composite's `to_string()`
- **THEN** the text reports the composite level, member count, and each member's own diagnostic text

### Requirement: Meter binding fans out to every member

`CompositeLogger<Loggers...>` SHALL expose `bind_meter(Meter*) noexcept ->
core::Status` and forward the borrowed meter to every member exactly once in pack
order. An empty composite SHALL report success. The composite SHALL add no member
state, allocation, virtual dispatch, or atomic traffic, so it stays usable as the
logger type of a `TelemetryCorePolicy`.

#### Scenario: Every member receives the meter

- **WHEN** `bind_meter(&meter)` is called on a composite whose members are async
  loggers instantiated with that meter type, and the composite then logs and flushes
- **THEN** every member's counters observe the accepted record, so the composite
  path and the direct-member path produce the same counter totals

#### Scenario: Counter-free members accept the binding

- **WHEN** the composite contains `NullLogger` or a logger instantiated with
  `core::NullMeter` alongside metered members
- **THEN** the call succeeds and only the metered members publish counters

#### Scenario: Empty composite succeeds

- **WHEN** `CompositeLogger<>` is bound and then flushed
- **THEN** both calls report success and nothing is emitted anywhere

#### Scenario: Diagnostics survive binding

- **WHEN** `to_string()` is called on a composite after a successful binding
- **THEN** the tree dump still names the composite level, the member count, and
  each member's own diagnostic text, and a nested `CompositeLogger` still recurses

### Requirement: Meter binding keeps the first member failure

`bind_meter` SHALL visit every member even after a rejection and SHALL return the
first member failure, mirroring `flush()` and `quiesce()`, so a later member's
success never masks an earlier failure. The binding SHALL remain a cold
control-plane call that performs no record-path work.

#### Scenario: First failure wins

- **WHEN** one member rejects the binding (for example a member instantiated with a
  different meter type) and a later member accepts it
- **THEN** every member is still visited and `bind_meter` returns the first
  member's failure, never the later success

#### Scenario: Rejection surfaces at startup

- **WHEN** a `TelemetryCorePolicy` logger is a composite whose member rejects the
  meter binding
- **THEN** the composite propagates that failure to `TelemetryCore`, which fails
  initialization instead of running partially instrumented

### Requirement: Composite exposes aggregated diagnostics

`CompositeLogger<Loggers...>` SHALL aggregate `dropped()` and `pending()` over
all members when every member provides the snapshot; the empty composite and
`NullLogger` return zero. A member without the snapshot keeps the rest of the
logger surface but makes that aggregate method unavailable at compile time.
`DroppedStats` SHALL support additive accumulation.

#### Scenario: Drops sum across members

- **WHEN** a composite with two members reports different non-zero drops and a
  caller reads `composite.dropped()`
- **THEN** each `DroppedStats` field is the sum of the members' fields and
  `total()` is the sum of the member totals

#### Scenario: Pending records sum across members

- **WHEN** two members have different pending record counts
- **THEN** `composite.pending()` returns their sum

#### Scenario: Empty and Null composites report zero

- **WHEN** `CompositeLogger<>` or `CompositeLogger<NullLogger>` is queried
- **THEN** `dropped()` is all zeros and `pending()` is zero

#### Scenario: Members without snapshots are rejected at compile time

- **WHEN** a composite member does not provide `dropped()` or `pending()`
- **THEN** calling the corresponding composite method is a compile-time error,
  while the rest of the logger surface remains usable

### Requirement: Composite aggregates diagnostic snapshots

`CompositeLogger<Loggers...>` SHALL aggregate `skipped_records()` as the sum of
its members and expose `flush_diagnostic()`/`startup_diagnostic()` as the first
non-empty member value in pack order, when every member provides the
corresponding snapshot. The empty composite and `NullLogger` return zero or
empty. A member without a snapshot makes only that aggregate method unavailable
at compile time.

#### Scenario: Skip counts sum across members

- **WHEN** two members report different cumulative skipped-record counts
- **THEN** `composite.skipped_records()` returns their sum

#### Scenario: Diagnostics use the first non-empty member

- **WHEN** the first member's flush or startup diagnostic is empty and the second
  member's is non-empty
- **THEN** the composite returns the second member's text, and the first
  non-empty value wins when several are set

#### Scenario: Empty and Null composites report zero and empty

- **WHEN** `CompositeLogger<>` or `CompositeLogger<NullLogger>` is queried
- **THEN** `skipped_records()` is zero and both diagnostics are empty

#### Scenario: Missing snapshots reject only the aggregate

- **WHEN** a member does not provide `skipped_records()`, `flush_diagnostic()` or
  `startup_diagnostic()`
- **THEN** the corresponding composite method is a compile-time error while the
  rest of the logger surface remains usable

### Requirement: Composite logger suspend and resume for fork safety

`CompositeLogger<Loggers...>` SHALL expose non-terminal `suspend() noexcept -> core::Status` and `resume() noexcept -> core::Status` when every member supports suspension. `suspend()` SHALL drain accepted records, stop/join every worker, and release transport handles; `resume()` SHALL recreate/start workers with original configuration. Suspension SHALL be distinct from terminal `quiesce()` and preserve diagnostics and drop accounting.

#### Scenario: Both mirror members are suspended and resumed

- **WHEN** `suspend()` then `resume()` is called on `CompositeLogger<FileLogger<>, Iceoryx2Logger<>>`
- **THEN** both member workers are stopped and joined and transport handles released during suspension, and both workers operate again with the original configuration after resume

#### Scenario: Accepted records are drained before workers stop

- **WHEN** records are accepted immediately before `suspend()`
- **THEN** `suspend()` finishes delivering accepted records to each member before its worker stops

#### Scenario: Suspend is not quiescence

- **WHEN** a composite is suspended and later resumed
- **THEN** record methods work again after resume, unlike a quiesced logger, and no worker thread exists between suspension and resume

#### Scenario: Suspended composite renders diagnostics

- **WHEN** `to_string()` is evaluated while suspended
- **THEN** the composite renders its level, member count, and each member's diagnostic state without error
