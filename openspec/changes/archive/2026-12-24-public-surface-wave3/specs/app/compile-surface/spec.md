# Spec Delta

## MODIFIED Requirements

### Requirement: The application runtime body separates declaration and optional definitions

`application_impl_state.hpp` SHALL declare `ApplicationImpl<Policy>` and
`ApplicationImplState<Policy>` (with `ApplicationSupervision`) over an opaque state pointer
within recorded closure budgets (59 headers). Core definitions live in
`application_impl_definitions.hpp` (111), instruments in
`application_instruments_definitions.hpp` (81), events in `app/application_events.hpp`;
custom policies include core plus optional headers used. Public API and recorded facade
budget (≤ 50) stay unchanged.

#### Scenario: The runtime declaration surface stays lightweight

- **WHEN** the transitive closures of `application_impl_state.hpp`,
  `application_impl_definitions.hpp` and `application_instruments_definitions.hpp` are computed
- **THEN** they are at most the recorded closure budgets (59, 111 and 81 headers), and the
  sampled standalone include medians remain recorded in `quality/header-cost.tsv`

#### Scenario: Custom core and optional definitions preserve behavior

- **WHEN** custom-policy tests/examples/consumers include the core definitions and the
  optional instruments/events headers they use
- **THEN** `Application<CustomPolicy>` compiles, links and runs identically to before,
  including instruments, event subscribe/publish, supervision and shutdown

#### Scenario: Optional definitions are necessary only when used

- **WHEN** a lifecycle-only custom policy omits the instruments/events headers, or a TU uses
  an instrument/event method without its optional definitions header
- **THEN** the lifecycle-only TU compiles and links without those headers, while the missing
  optional header produces a diagnosable compile/link error

#### Scenario: Built-in policies and library units stay linked

- **WHEN** all built-in policy link probes, `nexigen_telemetry_core_*` probes, compile-surface
  fixtures and packaging consumers are built in COM and COM-free configurations
- **THEN** all link and run as before, with the public header count at the recorded shrink-only
  ceiling (575) and no new module edges/targets
