# Tasks

## 1. Throttling detection

- [x] 1.1 Add a `cpu.stat` reader that parses `nr_throttled` and `throttled_usec` for a budgeted group's cgroup path; verify a unit test parses a sample `cpu.stat` and reports a zero diff on a repeated read
- [x] 1.2 Add per-group throttled-state tracking (previous counters + edge flag) keyed by budgeted groups only; verify a non-budgeted group is skipped and a diff is detected on counter advance

## 2. Reporting (metric + log)

- [x] 2.1 Introduce a minimal execution-manager meter and register a monotonic per-group `exec.cpu.throttled_usec` counter at startup before the transport opens; verify the counter is present and grows on detection
- [x] 2.2 Emit one edge-triggered log record on the not-throttled → throttled transition and re-arm on recovery; verify sustained throttling emits a single log while the counter grows

## 3. Wiring and integration

- [x] 3.1 Call the detection from the suite supervisor tick (`supervisor_tick`) for budgeted groups; verify a budgeted suite exercising `cpu_quota_us` produces the counter and log under a real cgroup

## 4. Quality gates

- [x] 4.1 Build and pass 100% of unit tests under Debug, Release (`-O3 -march=native -flto` with latency gates), ThreadSanitizer (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer (`-DNEXIGEN_ENABLE_ASAN=ON`)
- [x] 4.2 Update Doxygen comments (`/// @brief`, `@param`, `@return`, `@tparam`) across the touched headers in `include/nexigen/exec/`
- [x] 4.3 Update the Mermaid diagrams in `docs/architecture.md` to show the throttling-detection tick and the new EM meter

## 5. Verification follow-ups

- [x] 5.1 Enforce the 39-character budgeted-group-name limit in manifest validation, add validation tests, and document it in the resource-groups delta and migration plan
- [x] 5.2 Prime the throttling baseline in `ExecutionTimeMonitor::initialize()` before applications launch and cover startup throttling in the tick test
- [x] 5.3 Wire an iceoryx2 `ExecutionManagerMetricSink` through the COM factory boundary, switch the counter to `MultiThreaded`, publish with `collect_now`, and cover the sink path
- [x] 5.4 Add the opt-in real-cgroup CI job and the `NEXIGEN_REQUIRE_REAL_CGROUP` guard that fails instead of skipping

## 6. Verification round 2 follow-ups

- [x] 6.1 Split sink construction from `start()`: the factory returns an unstarted sink, counters register first, then the transport starts; add start-order tests
- [x] 6.2 Prime the baseline in a separate initialization step without publishing, update the cold-path requirement and add a monitor-level sink test
- [x] 6.3 Refresh proposal/design impact, dependency, and migration wording for the bounded name and the COM metrics dependency
