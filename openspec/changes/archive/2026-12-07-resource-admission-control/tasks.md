# Tasks

## 1. Machine capacity model

- [x] 1.1 Add a machine-capacity value (CPU count + memory bytes) with a host-query default (`sysconf(_SC_NPROCESSORS_ONLN)` and `_SC_PHYS_PAGES * _SC_PAGESIZE`); verify a unit test reads back the host values on the CI host
- [x] 1.2 Add optional `cpu_count` and `memory_mb` to `Machine` with `to_string`/`to_json`/`from_json`/`std::formatter`; verify the `exec/machine-manifest` capacity round-trip and zero-means-default scenarios pass in `tests/exec`

## 2. Admission validation

- [x] 2.1 Implement per-CPU CPU-bandwidth admission (sum `cpu_quota_us / cpu_period_us` over groups covering each CPU, reject above `1.0`); verify the `exec/admission-control` CPU scenarios (single budget, two-on-one, disjoint pins, overlapping pins, unpinned) pass
- [x] 2.2 Implement memory admission (sum `memory_max_mb` above machine memory is rejected); verify the memory scenarios pass
- [x] 2.3 Wire admission into the suite validation path so a rejection returns `InvalidArgument` and starts nothing; verify a rejected manifest publishes no `resource.json`

## 3. Integration and quality gates

- [x] 3.1 Build and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`)
- [x] 3.2 Update Doxygen comments (`/// @brief`, `@param`, `@return`, `@tparam`) across the touched headers in `include/nexigen/exec/`
- [x] 3.3 Update the Mermaid diagrams in `docs/architecture.md` to show the admission gate in the suite validation flow
