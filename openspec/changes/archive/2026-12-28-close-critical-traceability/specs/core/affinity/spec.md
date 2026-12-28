# Spec Delta

## MODIFIED Requirements

### Requirement: Single implementation behind module shims

`nexigen::runtime::affinity` SHALL be the uint64-mask compatibility
implementation and delegate CPU-set conversion/application to shared
`core/thread-management` machinery. Metrics/tracing `detail/affinity` headers
SHALL remain forward-only shims to `runtime::affinity`; retired chrono/logging
shims SHALL NOT reappear, and no module unit SHALL keep a private
`cpu_set_t`-converting copy. ExecutionManager CPU lists and thread specs SHALL
use public CPU vocabulary, not a third representation.

#### Scenario: Audit finds one implementation and four forwarders

- **WHEN** the affinity-related units are audited
- **THEN** legacy pin/query behavior is preserved, the remaining metrics and tracing headers forward to `runtime::affinity`, no chrono or logging affinity shim exists, and only the shared runtime/core machinery converts CPU values for operating-system calls

#### Scenario: Existing call sites and suites unchanged

- **WHEN** legacy `detail::pin_self`/`detail::self_affinity` calls are exercised
- **THEN** zero-mask rejection, calling-thread pinning, low-64-bit readback, and error mapping behave as before, including for workers not yet migrated by a caller
