# Spec Delta

## MODIFIED Requirements

### Requirement: Installable header and library tree

The project SHALL define install rules that place public headers under `include/nexigen/` (not `detail/`) and every built module archive using `GNUInstallDirs`. Only the nine documented definitions-support headers SHALL be installed as detail exceptions: the eight `app/detail/` headers (six COM-only: `application_impl.hpp`, `application_impl_definitions.hpp`, `application_impl_state.hpp`, `application_instruments_definitions.hpp`, `application_supervision.hpp`, `iceoryx2_policy_impl.hpp`; COM-free `telemetry_core_impl.hpp` and `policies_impl.hpp` in both modes) plus `metrics/detail/meter_impl.hpp` in both modes. No `.cpp`, `.cc` or `.c` file SHALL be installed under `<prefix>/<includedir>`.

#### Scenario: Headers are installed

- **WHEN** `cmake --install <build-dir> --prefix <prefix>` runs after a default build
- **THEN** `<prefix>/include/nexigen/` contains the core, chrono, logging, metrics, tracing, diagnostics, app, exec, and hub public headers

#### Scenario: Detail headers are not installed

- **WHEN** the same install runs
- **THEN** no path under `<prefix>/include/nexigen/*/detail/` exists except the nine documented definitions-support headers allowed for that COM mode: three COM-free support headers (`telemetry_core_impl.hpp`, `policies_impl.hpp`, `metrics/detail/meter_impl.hpp`) in both modes and all nine in a COM build

#### Scenario: No source file is installed under include

- **WHEN** the same install runs
- **THEN** no file ending in `.cpp`, `.cc` or `.c` exists under `<prefix>/include/`

#### Scenario: Every installed header compiles on its own

- **WHEN** a translation unit that includes one installed public header is compiled against the installed prefix, for every installed public header
- **THEN** every such unit compiles

#### Scenario: Archives are installed

- **WHEN** the same install runs
- **THEN** the static archive of every compiled module exists in `<prefix>/lib/`, including `core`, `runtime` and the telemetry, app, exec, hub, recorder, canopen and hardware modules that are built
