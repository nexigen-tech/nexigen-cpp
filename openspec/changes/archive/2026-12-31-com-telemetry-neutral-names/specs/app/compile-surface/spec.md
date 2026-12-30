# Spec Delta

## MODIFIED Requirements

### Requirement: The library instantiates the built-in policies

The library SHALL define, in compiled units under `src/app/`, exactly one explicit
instantiation of `Application<Policy>` per built-in policy (`policies::ConsolePolicy`,
`policies::FilePolicy`, the canonical COM tag, `policies::NullPolicy`), so a consumer
that names a built-in policy links against the library's instantiation. Another
`ComPolicy` tag is a user-defined policy. The public header SHALL declare the same
instantiations as `extern template`.

#### Scenario: Built-in policies link without consumer instantiation

- **WHEN** a program uses `Application<policies::ConsolePolicy>` and links `nexigen::app`
- **THEN** it links, and its own object file contains no definition of the facade's member functions

#### Scenario: All four built-in policies are covered

- **WHEN** the library's compiled units are inspected
- **THEN** each of the four built-in policies has exactly one explicit instantiation,
  with `ComPolicy<'I','C','E','X'>` as the canonical COM type

### Requirement: A user-defined policy is supported through a documented definitions unit

Custom `Application<Policy>` SHALL include `app/detail/application_impl_definitions.hpp`
plus the instruments/events headers it uses; custom `TelemetryCore` includes
`detail/telemetry_core_impl.hpp`; custom COM policy/consumer its support header. No
installed header SHALL include a source file. `app/detail/` SHALL hold only the six
documented definitions-support files (`telemetry_core_impl.hpp`/`policies_impl.hpp` in
both COM modes, the rest COM-only), none public API or `FILE_SET HEADERS`.

#### Scenario: A custom policy instantiates in the user's TU

- **WHEN** an example defines its own policy, includes `nexigen/app/application.hpp` and the
  application definitions header (or `nexigen/app/telemetry_core.hpp` and the telemetry core
  definitions header), and links `nexigen::app`
- **THEN** it compiles and runs with the same behavior as before the change

#### Scenario: Omitting the definitions unit is a diagnosable error

- **WHEN** a translation unit names `Application<CustomPolicy>` or `TelemetryCore<CustomPolicy, ...>`
  and does not include its definitions header
- **THEN** the build fails — at compile time under the project's `-Werror`, otherwise at link
  with undefined references — and the package documentation names the header to include

#### Scenario: No header includes a source file

- **WHEN** every header under `include/` is scanned for an `#include` naming a `.cpp`, `.cc` or
  `.c` file
- **THEN** no match is found

#### Scenario: The definitions are included once per instantiation

- **WHEN** a consumer translation unit instantiates `Application<CustomPolicy>` or
  `TelemetryCore<CustomPolicy, ...>`
- **THEN** it includes the definitions header once, and no separate compiled definitions unit
  is required

#### Scenario: The implementation header is not public API

- **WHEN** the installed header set is listed in COM and COM-free packages
- **THEN** the six documented `app/detail/` headers are present only as definitions support
  and are not part of any public header file set; `nexigen/app/application_impl_definitions.hpp`
  does not exist and `telemetry_core_impl.hpp`/`policies_impl.hpp` are installed in both COM
  modes while the application and COM support headers remain COM-only

#### Scenario: Optional feature definitions are included on demand

- **WHEN** a custom policy calls `counter`, `gauge`, `histogram` or `subscribe`/`publish`
- **THEN** it includes `application_instruments_definitions.hpp` or `application_events.hpp`
  respectively, while a lifecycle-only policy omits them and still compiles and links

### Requirement: Built-in TelemetryCore policies are instantiated by the library

The library SHALL explicitly instantiate `TelemetryCore<Policy>` and
`make_telemetry_core<Policy, 256, 8>` for the COM-free built-in policies in
`src/app/telemetry_core.cpp` and the canonical COM policy in the COM-gated
`src/app/telemetry_core_COM.cpp`, with matching `extern template` declarations in
`nexigen/app/telemetry_core.hpp`. A built-in consumer SHALL link the library instantiation;
another `ComPolicy` tag is a custom policy and uses the definitions support header.

#### Scenario: Built-in TelemetryCore policies link without consumer instantiation

- **WHEN** a program calls `make_telemetry_core<policies::ConsolePolicy>()` (and likewise for
  File, Null and the canonical COM policy) and links `nexigen::app`
- **THEN** it links and its object file contains no definition of the instantiated
  `TelemetryCore` members or factory

#### Scenario: All four TelemetryCore built-in policies are covered

- **WHEN** the compiled instantiation units and probe executables are inspected
- **THEN** each of the four built-in policies has exactly one explicit instantiation and its
  link probe passes in the corresponding COM configuration

#### Scenario: Custom policy definitions are installed and usable

- **WHEN** an out-of-tree consumer defines a custom policy, includes
  `nexigen/app/detail/telemetry_core_impl.hpp` and links `nexigen::app` in a COM-free package
- **THEN** the consumer compiles, links and initializes with the installed definitions support

### Requirement: Policy headers are declaration surfaces with definitions support

The concrete public policy headers (`console_policy.hpp`, `file_policy.hpp`,
`com_policy.hpp`, `null_policy.hpp`) SHALL declare policies, hooks and
diagnostics without concrete logger/sink/settings or `nlohmann/json.hpp`
includes, closure ≤ 30 each; the `policies.hpp` umbrella is removed (ADR 0122).
Hook/JSON definitions live in installed `app/detail/policies_impl.hpp` (COM-free)
and `com_policy_impl.hpp` (COM); callers include them with identical output.

#### Scenario: Policy headers stay lightweight

- **WHEN** the transitive project-include closures of the concrete policy headers
  are computed
- **THEN** each is within its recorded 30-header budget, `json_direct_carriers` is at most 6
  and `header_closure_over_50` is at most 0 (the recorded `quality/build-budget.tsv` ceilings)

#### Scenario: Policy behavior and diagnostics are unchanged

- **WHEN** the policy tests, COM frame tests, format/JSON checks and examples run in COM
  and COM-free builds
- **THEN** hooks create the same components with the same diagnostics, and `to_string`,
  `std::format` and `to_json`/`from_json` output is byte-identical to before the split

#### Scenario: Policy definitions support is installed and documented

- **WHEN** the package is installed in COM and COM-free modes
- **THEN** `policies_impl.hpp` is installed in both modes, `com_policy_impl.hpp` only in
  COM mode, the packaging smoke/allowlist checks pass, and a consumer that omits the support
  header when calling hooks fails with a diagnosable compile/link error
