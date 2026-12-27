# Spec Delta

## MODIFIED Requirements

### Requirement: Policy headers are declaration surfaces with definitions support

The concrete public policy headers (`console_policy.hpp`, `file_policy.hpp`,
`iceoryx2_policy.hpp`, `null_policy.hpp`) SHALL declare policies, hooks and
diagnostics without concrete logger/sink/settings or `nlohmann/json.hpp`
includes, closure ≤ 30 each; the `policies.hpp` umbrella is removed (ADR 0122).
Hook/JSON definitions live in installed `app/detail/policies_impl.hpp` (COM-free)
and `iceoryx2_policy_impl.hpp` (COM); callers include them with identical output.

#### Scenario: Policy headers stay lightweight

- **WHEN** the transitive project-include closures of the concrete policy headers
  are computed
- **THEN** each is within its recorded 30-header budget, `json_direct_carriers` is at most 6
  and `header_closure_over_50` is at most 2 (the recorded `quality/build-budget.tsv` ceilings)

#### Scenario: Policy behavior and diagnostics are unchanged

- **WHEN** the policy tests, Iceoryx2 frame tests, format/JSON checks and examples run in COM
  and COM-free builds
- **THEN** hooks create the same components with the same diagnostics, and `to_string`,
  `std::format` and `to_json`/`from_json` output is byte-identical to before the split

#### Scenario: Policy definitions support is installed and documented

- **WHEN** the package is installed in COM and COM-free modes
- **THEN** `policies_impl.hpp` is installed in both modes, `iceoryx2_policy_impl.hpp` only in
  COM mode, the packaging smoke/allowlist checks pass, and a consumer that omits the support
  header when calling hooks fails with a diagnosable compile/link error

### Requirement: The application runtime body separates declaration and optional definitions

`application_impl_state.hpp` SHALL declare `ApplicationImpl<Policy>` and
`ApplicationImplState<Policy>` (with `ApplicationSupervision`) over an opaque state pointer
within recorded closure budgets (60 headers). Core definitions live in
`application_impl_definitions.hpp` (112), instruments in
`application_instruments_definitions.hpp` (85), events in `app/application_events.hpp`;
custom policies include core plus optional headers used. Public API and recorded facade
budget (≤ 50) stay unchanged.

#### Scenario: The runtime declaration surface stays lightweight

- **WHEN** the transitive closures of `application_impl_state.hpp`,
  `application_impl_definitions.hpp` and `application_instruments_definitions.hpp` are computed
- **THEN** they are at most the recorded closure budgets (60, 112 and 85 headers), and the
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
  ceiling (500) and no new module edges/targets
