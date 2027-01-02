# Spec Delta

## MODIFIED Requirements

### Requirement: The install surface is the public file sets

The project SHALL install the public header file sets of its targets plus exactly the `both`/`com_only` definitions-support rows from `cmake/definitions-support.tsv` (ADR 0051). A private-file-set or internal header SHALL NOT be installed, and the installed tree SHALL pass `tests/packaging/smoke_test.sh`.

#### Scenario: Detail headers are not installed

- **WHEN** `cmake --install` runs
- **THEN** only the registry rows allowed for the COM mode appear under `<prefix>/include/nexigen/*/detail/`, and no private or internal header is installed

#### Scenario: Public headers are installed from the file sets

- **WHEN** a target's public file set gains a header
- **THEN** that header appears in the installed tree without editing the install rules

### Requirement: A module may be reorganized inside its rank

A module's headers and sources MAY move into subdirectories of the module without changing its rank or its module name. A moved public header SHALL leave a marked forwarding shim at its old path, and repository code SHALL use the new path.

#### Scenario: A subdivision keeps the rank

- **WHEN** a public header moves into a subdirectory of its module and its old path holds a marked forwarding shim
- **THEN** `cmake/layering.tsv` is unchanged, the layering gate passes with the shim within budget, and only `tests/contracts/shim_compat_test.cpp` may include it

#### Scenario: Internal code follows the new path

- **WHEN** the layering gate scans repository code that includes the moved header and a non-compatibility file that includes the shim
- **THEN** the new-path include passes while the shim include exits non-zero naming the shim path and offending file
