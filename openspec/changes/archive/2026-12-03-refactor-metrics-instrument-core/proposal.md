# Proposal

## Why

The metrics module carries three near-identical copies of the seqlock double-buffer handshake (descriptive-statistics, explicit-histogram, exponential-histogram), six near-identical instrument skeletons (~700 lines of boilerplate), and a Prometheus renderer that reimplements `core::FixedWriter` with `snprintf`. The memory-ordering code — the hardest part of the module to get right — currently exists in three independent copies, and adding a seventh instrument means hand-rolling the whole skeleton again. This is the deferred "Change 2" cleanup from `harden-metrics-registry-and-hot-path`. It is the right time because that hardening just landed against a green, high-coverage baseline (470k+ checks under Debug/Release/ASan/TSan), so the refactor can be verified purely by "same behavior, same tests, gate still green".

## What Changes

- Extract one `detail::SeqLockBank<Payload>` replacing the three duplicated slot/bank seqlock implementations, keeping the existing `alignas(64)` slot layout and `std::memory_order` choices.
- Introduce a CRTP `detail::InstrumentFacade` base that collapses the six repeated instrument skeletons (policy constants, deleted copy/move, `MeterPasskey` constructor, `harvest_thunk`, `read()`/`snapshot()` with `requires(Access == Readable)`, `to_string()`/free `to_string`/`std::formatter`/`to_json`, and the `static_assert` block).
- Switch the Prometheus renderer's integer formatting from `snprintf` to `std::to_chars` (byte-identical, locale-free), the deferred "`to_chars` in Prometheus" item; `%.17g` doubles and label escaping are Prometheus-specific and stay unchanged.

No behavior change: same wire formats, same latency gates, same memory layouts, same record ordering.

## Capabilities

### New Capabilities

None — this is a pure implementation refactor.

### Modified Capabilities

None — no requirement-level behavior changes (see `skip_specs: true` in `.openspec.yaml`).

## Impact

- **Code**: `include/nexigen/metrics/{counter,gauge,state_gauge,descriptive_statistics,explicit_histogram,exponential_histogram}.hpp`, new `include/nexigen/metrics/detail/seq_lock_bank.hpp` and `instrument_facade.hpp`, `src/metrics/prometheus_render.cpp`.
- **Performance / latency**: recording hot paths unchanged (same atomics, same memory order, same shard geometry). Prometheus cold-path rendering becomes marginally faster (`std::to_chars` vs `snprintf`), still allocation-free.
- **Memory**: no layout change; `SeqLockBank` keeps `alignas(64)` slots and the same `bank[2] + seq + active` footprint.
- **Tests**: all existing metrics suites must pass unchanged; `nexigen_complexity_gate` must stay green (this refactor is expected to *reduce* the CCN of the largest instrument TUs).
