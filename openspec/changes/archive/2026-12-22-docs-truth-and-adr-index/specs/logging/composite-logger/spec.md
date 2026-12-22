# Spec Delta

## MODIFIED Requirements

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
