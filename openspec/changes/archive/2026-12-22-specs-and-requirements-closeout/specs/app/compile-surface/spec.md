# Spec Delta

## MODIFIED Requirements

### Requirement: Policy headers are declaration surfaces with definitions support

The public policy headers and `policies.hpp` SHALL declare policy structs, aliases, hook
signatures and diagnostics without concrete logger/sink/settings or `nlohmann/json.hpp`
includes, with project-include closure ≤ 30 each. Concrete hook/JSON definitions SHALL live in
installed `app/detail/policies_impl.hpp` (COM-free) and `iceoryx2_policy_impl.hpp` (COM);
built-in units and consumers calling hooks or serializing SHALL include them, with identical
behavior and output.

#### Scenario: Policy headers stay lightweight

- **WHEN** the transitive project-include closures of the policy headers and `policies.hpp`
  are computed
- **THEN** each is within its recorded 30-header budget, `json_direct_carriers` is at most 8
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

### Requirement: The application runtime body separates supervision from lifecycle

`nexigen/app/detail/application_impl_state.hpp` SHALL delegate optional PHM/EM/SM supervision
handle ownership, construction, reporting and release to `detail::ApplicationSupervision`
declared in the same header, so the lifecycle body does not own those handles directly. The
public `nexigen/app/application.hpp` API, recorded closure budget (≤ 50 headers; measured 38)
and behavior SHALL stay unchanged.

#### Scenario: Supervision lives in the detail helper

- **WHEN** `application_impl_state.hpp` is inspected
- **THEN** supervision handle state, service-name resolution, construction, reporting methods
  and shutdown release live in `ApplicationSupervision`, and `ApplicationImpl` and
  `ApplicationImplState` delegate to it

#### Scenario: Supervision behavior is unchanged

- **WHEN** the supervision and runtime tests run with supervision disabled, enabled, on partial
  failure and on shutdown
- **THEN** handles are constructed once, failures return the same `ApplicationCreateError`
  with rollback, reporting/query methods return the same statuses/payloads and shutdown releases
  handles in the same order

#### Scenario: The public application closure is unchanged

- **WHEN** the transitive project-include closure of `nexigen/app/application.hpp` is computed
  and the public header set is listed
- **THEN** it remains at most 50 headers (measured 38), no public header is added by this
  consolidation, and the six `app/detail/` definitions-support headers remain outside the
  public `FILE_SET HEADERS`

### Requirement: The application runtime body separates declaration and optional definitions

`application_impl_state.hpp` SHALL declare `ApplicationImpl<Policy>` and
`ApplicationImplState<Policy>` (with `ApplicationSupervision`) over an opaque state pointer
within recorded closure budgets (53 headers). Core definitions live in
`application_impl_definitions.hpp` (99), instruments in
`application_instruments_definitions.hpp` (76), events in `app/application_events.hpp`;
custom policies include core plus optional headers used. Public API and recorded facade
budget (≤ 50) stay unchanged.

#### Scenario: The runtime declaration surface stays lightweight

- **WHEN** the transitive closures of `application_impl_state.hpp`,
  `application_impl_definitions.hpp` and `application_instruments_definitions.hpp` are computed
- **THEN** they are at most the recorded closure budgets (53, 99 and 76 headers), and the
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
  ceiling (555) and no new module edges/targets
