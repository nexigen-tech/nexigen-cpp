# Tasks

## 1. Remove the dead macro definition

- [x] 1.1 Delete `target_compile_definitions(nexigen_tracing_tests PRIVATE NEXIGEN_TRACING_TESTING)` from `tests/CMakeLists.txt`.

## 2. Verification

- [x] 2.1 Build (`cmake --build build -j 64`) and run the tracing suite; verify 0 failures and no remaining `NEXIGEN_TRACING_TESTING` references outside archived OpenSpec artifacts.
