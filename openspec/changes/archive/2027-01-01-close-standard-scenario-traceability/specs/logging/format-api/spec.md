# Spec Delta

## MODIFIED Requirements

### Requirement: Compile-time format/argument checking

Because the wrapper's format member is a `std::format_string<Args...>` produced by a `consteval` constructor, any call whose format string does not match the supplied argument types SHALL fail to compile; no runtime format-error path can reach the logging pipeline. The test suite compiles a negative probe and asserts the compiler rejects the mismatched call while a matching probe compiles.

#### Scenario: Mismatched replacement type is a build error

- **WHEN** code attempts a call with a format specifier that does not match the argument type, such as `logger.info("value {:d}", std::string{"s"})`
- **THEN** compilation fails with a diagnostics-quality consteval/format error before any logging machinery is involved, while a matching probe compiles
