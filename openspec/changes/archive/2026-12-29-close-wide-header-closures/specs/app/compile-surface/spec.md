# Spec Delta

## MODIFIED Requirements

### Requirement: The application header declares the facade and does not define the runtime

`nexigen/app/application.hpp` SHALL declare `Application<Policy>` and member
functions without defining the runtime body or state. Types used only via
pointers/references in facade signatures SHALL be forward-declared (`metrics::Counter`,
`metrics::Gauge`, `metrics::Histogram`, `com::Node`, `com::EventProducer<T>`,
`tracing::Tracer`); by-value types SHALL be included. `hw/can/com/can_client.hpp`
SHALL leave the installed library surface and live in the tool-only `tools/can-support`
layer.

#### Scenario: The header carries no runtime body

- **WHEN** the header is inspected for member function bodies, member state (beyond the opaque implementation pointer) and `fprintf`
- **THEN** none is present

#### Scenario: The facade's transitive closure stays within budget

- **WHEN** the transitive project-include closure of `nexigen/app/application.hpp` is computed
- **THEN** it is at most 50 headers

#### Scenario: Standalone inclusion cost drops

- **WHEN** `#include <nexigen/app/application.hpp>` is compiled standalone with the project flags before and after the change
- **THEN** the after time is at most 50 % of the before time (prototype: 4.27 s → 1.32 s)

#### Scenario: The adapter's standalone include cost drops

- **WHEN** `#include <nexigen/tools/can/can_client.hpp>` is compiled standalone through the tool-support include path before and after the move
- **THEN** the after time does not regress against the pre-move `hw/can/com/can_client.hpp` baseline (the header left the installed `app` compile surface)

### Requirement: The application runtime body separates supervision from lifecycle

`nexigen/app/detail/application_impl_state.hpp` SHALL delegate optional PHM/EM/SM supervision
handle ownership, construction, reporting and release to `detail::ApplicationSupervision`
declared in the same header, so the lifecycle body does not own those handles directly. The
public `nexigen/app/application.hpp` API, recorded closure budget (≤ 50 headers; measured 24)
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
- **THEN** it remains at most 50 headers (measured 24), no public header is added by this
  consolidation, and the six `app/detail/` definitions-support headers remain outside the
  public `FILE_SET HEADERS`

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
  and `header_closure_over_50` is at most 0 (the recorded `quality/build-budget.tsv` ceilings)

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
