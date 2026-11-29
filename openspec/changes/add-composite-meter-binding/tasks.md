# Tasks

## 1. Composite meter binding

- [x] 1.1 Add `bind_meter(Meter*)` to `CompositeLogger` in
      `include/nexigen/logging/composite_logger.hpp`: forward to every member via
      `for_each`, combine with `core::sink_pack::combine` so the first failure
      wins, and document the cold-path contract with Doxygen (`@brief`, `@tparam`,
      `@param`, `@return`).
- [x] 1.2 Extend `tests/logging/composite_logger_test.cpp` with a
      `test_bind_meter_fanout` case proving counter parity with the direct-member
      path (`CountingMeter` members).
- [x] 1.3 Cover reject/accept mixing: a member instantiated with a different meter
      type makes the composite return `InvalidArgument` while every member is still
      visited; `NullLogger` and `NullMeter` members accept the call.
- [x] 1.4 Cover the empty composite (`CompositeLogger<>`) returning success, and
      assert `to_string()` still renders level, member count and the nested member
      dumps after binding.
- [x] 1.5 Pin the new policy-facing surface with a compile-time probe:
      `bind_meter(static_cast<core::NullMeter*>(nullptr))` is `noexcept` and returns
      `core::Status` on `CompositeLogger<ConsoleLogger<>, NullLogger>`.

## 2. Documentation

- [x] 2.1 Fix the logging capability inventory in `docs/architecture.md`: the list
      claims 14 capabilities and omits `logger-quiescence`; make it 15 with the
      missing entry.
- [x] 2.2 Mention in the logging section that `detail::LoggerCore`, `NullLogger`
      and `CompositeLogger` all expose the meter-binding hook required by the
      infrastructure policy.

## 3. Verification

- [x] 3.1 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency gates included), ThreadSanitizer
      (`-DNEXIGEN_ENABLE_TSAN=ON`), and AddressSanitizer
      (`-DNEXIGEN_ENABLE_ASAN=ON`).
- [x] 3.2 Confirm the accepted-record latency gates still pass (accepted ≤20 ns,
      metered ≤20 ns) and that the composite hot path gained no dispatch, atomic or
      allocation.
- [x] 3.3 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 3.4 Run `openspec validate --strict` for the change.
