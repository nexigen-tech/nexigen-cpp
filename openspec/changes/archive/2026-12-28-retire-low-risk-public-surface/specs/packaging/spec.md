# Spec Delta

## MODIFIED Requirements

### Requirement: Installable header and library tree

The project SHALL install public headers under `include/nexigen/` (not `detail/`) and
module archives using `GNUInstallDirs`. Installed detail-header exceptions SHALL be
exactly `cmake/definitions-support.tsv` rows allowed for the COM mode (`both` always,
`com_only` only with `NEXIGEN_ENABLE_COM=ON`): twelve rows, four `both`, eight `com_only`
(four synchro/detail support headers). No other `detail/` header or `.cpp`/`.cc`/`.c`
file SHALL install under `<prefix>/<includedir>`.

#### Scenario: Headers are installed

- **WHEN** `cmake --install <build-dir> --prefix <prefix>` runs after a default build
- **THEN** `<prefix>/include/nexigen/` contains the core, chrono, logging, metrics, tracing, diagnostics, app, exec, and hub public headers

#### Scenario: Detail headers are not installed

- **WHEN** the same install runs
- **THEN** no path under `<prefix>/include/nexigen/*/detail/` exists except the `cmake/definitions-support.tsv` rows allowed for that COM mode (currently four `both` support headers in COM-free and all twelve in a COM build)

#### Scenario: No source file is installed under include

- **WHEN** the same install runs
- **THEN** no file ending in `.cpp`, `.cc` or `.c` exists under `<prefix>/include/`

#### Scenario: Every installed header compiles on its own

- **WHEN** a translation unit that includes one installed public header is compiled against the installed prefix, for every installed public header
- **THEN** every such unit compiles

#### Scenario: Archives are installed

- **WHEN** the same install runs
- **THEN** the static archive of every compiled module exists in `<prefix>/lib/`, including `core`, `runtime` and the telemetry, app, exec, hub, recorder, canopen and hardware modules that are built
