# Spec Delta

## MODIFIED Requirements

### Requirement: SHA-256 in the base library

The verified SHA-256 implementation SHALL live in `nexigen::core::integrity`
with incremental update and finalize, hex rendering, and file hashing. The old
`nexigen::exec` alias names were retired by the public-surface compression
(ADR 0122); callers use the `nexigen::core::integrity` names directly.

#### Scenario: Existing call sites keep compiling

- **WHEN** code using `nexigen::core::integrity::Sha256`, `sha256_hex`, or `sha256_file` is rebuilt
- **THEN** it compiles and produces the same digests as before the move

#### Scenario: Known digest matches

- **WHEN** the empty string and `"abc"` are hashed
- **THEN** the hex results equal the FIPS 180-4 values
