# nexigen-cpp ⚡

The backbone of the **nexigen** ecosystem — an ultra-high performance C++23 core library designed for hard real-time systems and hardware simulator platforms. Purpose-built for minimum latency execution under **Ubuntu 26.04 LTS** (and modern Linux environments).

**Platform support (ADR 0141):** Tier 1 is Linux x86-64 (CI baseline Ubuntu 24.04 / `gcc:15`, production target Ubuntu 26.04 LTS, GCC 15.2+ / Clang 18+, CMake 3.28+); Tier 2 is experimental Linux ARM64 with no CI, latency, ABI or package guarantees; non-Linux platforms are unsupported and fail closed at configure time. The Base COM-free (`NEXIGEN_ENABLE_COM=OFF`), Full COM + iceoryx2 and non-production stub profiles are documented in [`docs/platform-support.md`](docs/platform-support.md).

## 🚀 Key Architectural Features
* **Real-Time Ready:** Strictly zero-lock (lock-free / wait-free primitives) implementation within critical execution data paths (hot paths).
* **Deep OS Integration:** Direct interaction with low-level Linux system calls (`epoll`, `signalfd`, `inotify`, POSIX signals, and high-resolution timers).
* **Zero-Cost Abstractions:** O3, native architecture deployment (`-march=native`), and Link-Time Optimization (LTO) for bare-metal execution speed.
* **Spec-Driven:** executable OpenSpec capabilities and scenarios are validated on every change; GCC and Clang both build under `-Werror`.

### Repository facts (generated)

<!-- architecture-facts:begin -->
| Fact | Value |
|---|---:|
| `modules` | 18 |
| `headers_total` | 534 |
| `headers_public` | 480 |
| `headers_detail` | 54 |
| `source_cpp` | 276 |
| `cli_tools` | 22 |
| `capabilities` | 253 |
| `requirements` | 1940 |
| `scenarios` | 5975 |
| `adrs` | 146 |
| `archived_changes` | 442 |
<!-- architecture-facts:end -->

Test-source budget: `cmake/test-size-budget.tsv` is `# ceiling 0` with no rows
after the final `split-test-suites-wave3` wave (ADR 0124); the test-size gate
stays active for future over-threshold sources.

Archive record integrity (ADR 0134/0135): the append-only
`quality/archive-fact-corrections.tsv` ledger requires every `successor` to
resolve to an active change directory or archived change name/suffix; the
one-time cleanup removed 92 unresolvable preflight rows (894 → 802 data rows),
restored the archived hub-retirement baseline from commit `676b5ea0` and the
archived `docs-record-integrity` baseline (ADR 0135), and the final closeout
reaches 3 572 data rows (`1 084 + 96 + 97 + 98 + 98 + 99 + 99 + 100 + 101 + 102 + 102 + 103 + 208 + 105 + 106 + 106 + 107 + 107 + 108 + 108 + 109 + 109 + 110 + 110`, zero preflight, ADR 0137/0138/0139/0140/0141/0142/0143/0144/0145/0146/0147); post-archive archive freeze
checks use a modified-only `--diff-filter=M` diff, while active quality prose
reflects the post-hub 480/534 header and refreshed 10-of-10 within `1 249 s` test-cycle truth (ADR 0138).

## 🛠️ Core Components
* **`core`** — wait-free SPSC ring buffers, the `Result`/`Status` error model, JSON vocabularies and the shared private JSON-schema validation runtime (`nexigen::core::json_schema` in `json_field.hpp` / `src/core/json_field.cpp`, ADR 0123) with paired private declaration-header/compiled-unit generated schema outputs (`generated/json_schema_validation.{hpp,cpp}`, manifest `production_descriptors 3`, ADR 0126), with the generator split into bounded private `json_contract_*` modules and the compiled-data tests split into support/surface/ownership suites (ADR 0127); plus the shared observability plumbing in one place (`sink_pack::Fanout` fan-out scaffold, `sink_io` file-descriptor path, `settings_io` loader vocabulary, `affinity` pinning) and the cold-path thread vocabulary (`CpuSet`, `ThreadSpec`, `ThreadApplyReport`, `apply_thread_spec_self`).
* **`chrono`** — monotonic timestamps, the calibrated TSC `StampSource`, UTC formatting, and the clock service.
* **`logging`** — asynchronous sharded loggers (console, file, composite, null) with anti-spam and JSONL output.
* **`metrics`** — wait-free counters, gauges, statistics, and histograms with background harvesting and sinks.
* **`tracing`** — RAII spans, cross-thread context propagation, and console/JSONL/Perfetto trace sinks.
* **`diagnostics`** — the allocation-free `Stopwatch` and the RAII `ScopedStopwatch` budget guard.
* **`app`** — `Application<Policy>` over `TelemetryCore<Policy>`: CLI, settings, transport node, policy-selected telemetry, optional supervision, and the `signalfd` lifecycle.
* **`exec`** — Execution Manager, per-instance and per-suite supervision, detached suite supervisor, and the `nexigen-exec` CLI.
* **`com`** — transport-free SOA facade (`Node`, pub/sub, request/response, events, `Field`, `WaitSet`, E2E/schema wrappers) over a private compile-time-selected backend seam (`NEXIGEN_COM_BACKEND=iceoryx2|stub`, ADR 0136); opaque handles/raw byte views, zero `iox2` in installed headers, private iceoryx2 link-only backend through `nexigen::_com_backend_iceoryx2` with bundled private archives/licenses and no external iceoryx2 CMake dependency (ADR 0140), and fail-closed non-production stub smoke.

### Running the `nexigen::core` unit tests

Zero-dependency harness (`tests/core/core_test.cpp`, no GTest/Catch2). Tests build by default;
pass `-DNEXIGEN_BUILD_TESTS=OFF` at configure time to skip them entirely.

Release (production flags: `-O3 -march=native` + LTO, `-Werror`):

```bash
cmake -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
ctest --test-dir build/release --output-on-failure
```

Distribution artifacts can disable host-specific tuning while keeping `-O3` and
LTO:

```bash
cmake -B build/portable -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DNEXIGEN_NATIVE_ARCH=OFF
```

Release and RelWithDebInfo enable the ns-class latency gates by default. They are
meaningful only on dedicated hardware; shared CI runners configure with
`-DNEXIGEN_STRICT_LATENCY_TESTS=OFF` and still exercise the optimized code.

ThreadSanitizer (data-race check for lock-free queues and atomics):

```bash
cmake -B build/tsan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DNEXIGEN_ENABLE_TSAN=ON
cmake --build build/tsan
ctest --test-dir build/tsan --output-on-failure
```

AddressSanitizer/UBSan (leaks and out-of-bounds check):

```bash
cmake -B build/asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DNEXIGEN_ENABLE_ASAN=ON
cmake --build build/asan
ctest --test-dir build/asan --output-on-failure
```

All five GCC modes (Debug, Release, portable Release, TSan, ASan) must report
`100% tests passed`. TSan and ASan are mutually exclusive — enabling both at once
is a configure-time error. The same matrix runs in GitHub Actions via
[`.github/workflows/ci.yml`](.github/workflows/ci.yml).

**RTTI/exception policy (ADR 0048, ADR 0136).** `-fno-exceptions` is always
applied. COM-free builds (`NEXIGEN_ENABLE_COM=OFF`) use `-fno-rtti`;
COM-enabled builds (`NEXIGEN_ENABLE_COM=ON`) use `-frtti` for every project TU
through `nexigen_options` because the wire-identity helper preserves
`"__cxx__abi__" + typeid(T).name()` and mixed RTTI modes break ABI. The only
reviewed `typeid` use is `wire_type_name<T>()` in the installed
`com/transport_backend.hpp` with per-line `// NX_ALLOW_RTTI COM wire identity`
markers; production code otherwise stays RTTI-free (no `typeid`,
`dynamic_cast`, `<typeinfo>` or `std::type_info`), enforced by
`cmake/check_rtti_policy.py` together with the compile-command mode check.
Installed COM headers are transport-free and `NEXIGEN_COM_BACKEND` selects
`iceoryx2` (default, privately linked link-only through the installed
`nexigen::_com_backend_iceoryx2` wrapper and bundled private archives) or
non-production `stub` (ADR 0136, ADR 0140).

The local authoritative eight-cell matrix (Debug/Release/TSan/ASan with COM off
and on) is defined in `quality/test-matrix.tsv` and runs sequentially with `-j 64`
(never in parallel across cells):

```bash
scripts/run-test-matrix.sh -j 64
```

It writes per-cell logs and `build-matrix/test-matrix-summary.tsv`; use
`--dry-run` or `--list` to inspect the cells, and `--keep-going` to run past the
first failing cell. See
[`docs/agents/quality-gates.md`](docs/agents/quality-gates.md#full-test-matrix).

Wall-time budgets for the eight matrix cells and the two coverage tiers are
recorded as planning/reference ceilings in `quality/test-cycle-budget.tsv`.
`python3 cmake/report_test_cycle.py --root .` prints the measured-versus-budget
table and warns on overruns without failing any cell, tier or gate (ADR 0068;
budgets refreshed from the final 2026-12-30 measurement by ADR 0138:
66/270/64/262/90/309/68/312 and 185/456, all 10 scopes `within`; ADR 0080
records the earlier critical-path/scheduling work, targeted inner loop and
bounded-parallel static gate runner).

Clang is supported when paired with a C++23 standard library (`std::expected` is
required; an older libstdc++ fails even with a modern Clang):

```bash
cmake -B build/clang -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_COMPILER=clang++
cmake --build build/clang
ctest --test-dir build/clang --output-on-failure
```

### Coverage target

`NEXIGEN_ENABLE_COVERAGE=ON` instruments every target with `--coverage` and adds a
`coverage` custom target (GCC/Clang; no gcovr/lcov required):

```bash
cmake -B build/coverage -G Ninja -DCMAKE_BUILD_TYPE=Debug -DNEXIGEN_ENABLE_COVERAGE=ON
cmake --build build/coverage --target coverage
```

Every per-module line/branch floor is read from [`quality/ratchet.tsv`](quality/ratchet.tsv);
the target computes the `--module-fail-under`/`--branch-fail-under` gates itself (do not
pass `-DNEXIGEN_COVERAGE_FAIL_UNDER`). The canonical tiers are:

- `scripts/validate.sh --tier coverage` — the non-COM coverage tree; measured 96.7 %
  lines (31 660 / 32 756, branch 86.2 %; `app` 97.7 %; ADR 0108).
- `scripts/validate.sh --tier coverage-com` — the COM tree with all three headless viewers
  (`canview`, `logview`, `videoview`), scored under the `com-viewers` aggregate scope with
  a 95.3 % floor (measured 95.4 % lines / 83.2 % branch; `app` 97.5 %, `com` 97.4 %,
  `sm` 97.7 %; ADR 0108).
- `scripts/validate.sh --tier viewers --j 64` — the fast headless viewer contract tier
  (COM plus the three GUI-disabled viewers; no coverage measurement).

See [`docs/agents/quality-gates.md`](docs/agents/quality-gates.md#coverage) for the scoring
rules and [`quality/ratchet.tsv`](quality/ratchet.tsv) for the current per-module floors.
Coverage cannot be combined with ASan/TSan. Forked execution-manager supervisors flush gcov
counters before `_exit()`/`exec`, so control-plane work is measured too.

Optional verification depth:

```bash
# Cold-path syscall fault injection (Debug/coverage builds)
cmake -B build/faults -G Ninja -DCMAKE_BUILD_TYPE=Debug \
      -DNEXIGEN_ENABLE_FAULT_INJECTION=ON
cmake --build build/faults
ctest --test-dir build/faults --output-on-failure

# libFuzzer harness for the parser and wire-format surfaces (Clang only)
cmake -B build/fuzz -G Ninja -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_CXX_COMPILER=clang++ \
      -DNEXIGEN_BUILD_TESTS=OFF -DNEXIGEN_BUILD_EXAMPLES=OFF \
      -DNEXIGEN_BUILD_TOOLS=OFF -DNEXIGEN_BUILD_FUZZERS=ON
cmake --build build/fuzz --target nexigen_eds_sdo_fuzz
./build/fuzz/nexigen_eds_sdo_fuzz -runs=20000 tests/fuzz/corpus/eds_sdo
```

### Formatting

C++ sources are formatted with clang-format **22.1.8** using
[`.clang-format`](.clang-format). CI installs the same version through pip, so a
local run and the gate produce identical output:

```bash
python3 -m pip install --user clang-format==22.1.8
cmake --build build --target format        # rewrite sources in place
cmake --build build --target format-check  # fail if any file differs
```

The targets cover `include/`, `src/`, `tests/`, `examples/`, and `tools/`;
`openspec/` is documentation and is never reformatted.

The bulk reformat in commit `838d1b0` plus `.git-blame-ignore-revs` keeps
`git blame` readable; enable it once per clone:

```bash
git config blame.ignoreRevsFile .git-blame-ignore-revs
``` The profile keeps the
house style: 4-space indentation, attached braces, a 100-column limit, and
left-aligned pointers/references. Include order is preserved because modules
deliberately group headers by ownership.

### Install and consume

`cmake --install` writes headers, static archives, the `nexigen-exec`/`nexigen-export`
tools, and a CMake package (`nexigenConfig.cmake`, version file, exported targets
with the `nexigen::` namespace):

```bash
cmake -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
cmake --install build/release --prefix /opt/nexigen
```

A downstream project then uses the same target names as the source tree:

```cmake
find_package(nexigen 0.1 CONFIG REQUIRED)

add_executable(app main.cpp)
target_link_libraries(app PRIVATE nexigen::logging nexigen::metrics)
```

The package config resolves `Threads` and `nlohmann_json` for the consumer; an
installed `nlohmann_json` **exactly v3.12.0** must be discoverable (mandate 12:
nlohmann/json is the only permitted JSON library, version-pinned — the build
tree falls back to the pinned FetchContent archive for any other version, but
installed consumers have no fallback). Version
compatibility is same-minor (`0.1.x`). Configuration requires CMake 3.28+.

The default `iceoryx2` COM package is self-contained: `cmake --install` places
only the private static archives `libiceoryx2_cxx.a` and `libiceoryx2_ffi_c.a`
under `<prefix>/<libdir>/nexigen/private/` and the iceoryx2 `LICENSE-APACHE`,
`LICENSE-MIT` and `NOTICE.md` files under
`<prefix>/share/doc/nexigen/third-party/iceoryx2/`. `nexigenConfig.cmake`
defines the private `nexigen::_com_backend_iceoryx2` target from those archives
before `nexigenTargets.cmake`, so consumers need no external iceoryx2 CMake
package and never call `find_dependency(iceoryx2-cxx)`; no iceoryx2 headers,
shared libraries, `iceoryx2-*Config.cmake` files or `iceoryx2-cmake-modules`
are installed. A `stub` package emits an empty private block and installs no
iceoryx2 artifacts (ADR 0140).

The standalone consumer in `tests/packaging/consumer/` verifies the install
tree end to end:

```bash
./tests/packaging/smoke_test.sh build/release /tmp/nexigen-prefix
```

## 📡 `nexigen::core` and `nexigen::runtime` API

Header-only vocabulary plus the compiled runtime primitives, C++23, no exceptions/RTTI,
no heap allocation on hot paths. Link `nexigen::core` (alias of `nexigen_core`) for the
vocabulary and `nexigen::runtime` (alias of `nexigen_runtime`) for threads and queues,
then include what you use:

* **`<nexigen/core/result.hpp>`** — the error model. `ErrorCode` (`Ok`, `BufferFull`,
  `BufferEmpty`, `InvalidArgument`, `SystemError`, `NotInitialized`, `RateLimited`, `Conflict`),
  `constexpr to_string`/`from_string`, `to_json`/`from_json` (nlohmann::json, non-throwing
  under `JSON_NOEXCEPTION=1`) and `std::formatter<ErrorCode>`, plus
  `Result<T, E = ErrorCode>` / `Status` over `std::expected`. Branch on `has_value()`
  and read via `*res` / `.error()` — never `value()` (it aborts under `-fno-exceptions`).
* **`<nexigen/runtime/spsc_ring_buffer.hpp>`** — `SpscRingBuffer<T, Capacity>`, a
  wait-free bounded SPSC queue. **Contract:** exactly one producer thread calling
  `try_push` and exactly one consumer thread calling `try_pop`; any other topology
  is outside the contract. Capacity is compile-time and a positive power of two
  (rejected otherwise). `try_push`/`try_pop` each complete in a bounded number of
  steps (1–2 loads + 1 store, no CAS loops) — neither end can stall the other.
  `size()`/`is_empty()`/`is_full()` are *snapshots* for diagnostics, not
  synchronization, and `to_string()` renders a cold-path capacity/occupancy dump. The
  queue is non-copyable and non-movable: give it static or long-lived object storage.
* **`<nexigen/core/sink_pack.hpp>`** — `core::sink_pack::Fanout<Sinks...>`, the
  compile-time fan-out member pack behind the chrono/metrics/tracing composite sinks
  (one implementation instead of per-module copies; same placement precedent as
  `fixed_writer.hpp`/`settings_io.hpp`). Callback-free, virtual-free, hot-path free.
* **`<nexigen/core/sink_io.hpp>`** — `core::sink_io::open_output`/`write_all`/`fsync_fd`,
  the one cold-path file-descriptor path for the JSON/Chrome file sinks
  (EINTR/partial-write retry, close-on-exec, mode 0644, append-vs-truncate parity).
* **`<nexigen/runtime/thread_management.hpp>`** — `CpuSet` (fixed 1024-CPU inline
  value with legacy mask/vector conversion), `ThreadSpec` (name, CPUs,
  Other/FIFO/RR policy and priority, best-effort/required application), and the
  cold serialization vocabulary. Defaults preserve inherited attributes; no hot-path
  storage or allocation is involved. `apply_thread_spec_self` applies a copied spec
  on the calling worker before its main loop and returns a serializable
  `ThreadApplyReport`; required failures roll back, best-effort failures remain visible.
  See [`docs/thread-management.md`](docs/thread-management.md) for the full
  configuration and diagnostics guide.
* **`<nexigen/runtime/worker_thread.hpp>`** — `WorkerThread<Body>`, the one owner for a
  background `std::jthread`: it validates and self-applies a `ThreadSpec` before
  any body hook, publishes `ready`/`start_code`/`report`/`mask`, returns the
  `Required` attribute error and joins on failure, and requests stop + joins on
  destruction. The body is stored inline (no `std::function`): optional
  `on_start() -> Status` then required `run(std::stop_token)`. Declare the worker
  **last** in its owner. `ThreadSpec::has_requests()` and
  `effective_thread_spec(primary, fallback)` select a daemon fallback for an empty
  per-thread spec; `probe_thread_spec(spec)` checks a spec on a one-shot thread
  without touching the caller.
* **`<nexigen/runtime/thread_management.hpp>`** — `runtime::affinity::pin_self`/`self_affinity`
  (merged from the former affinity header), the uint64-core-mask thread-affinity
  surface for observability modules together with the `thread_management.hpp` machinery
  (calling-thread-only semantics: pin the worker as its first act; zero mask →
  `InvalidArgument`; cold-path, allocation-free).

**Serialization contract (all modules):** every public type exposes a cold-path
`std::string to_string() const` + free `to_string(const T&)`; every enum class exposes
constexpr `to_string`/`from_string`, ADL `to_json`/`from_json` and a `std::formatter`
specialization. The build resolves nlohmann::json via
`find_package(nlohmann_json 3.12.0 EXACT QUIET)` (mandate 12: nlohmann/json
https://github.com/nlohmann/json, exactly v3.12.0 — no other version) with a
FetchContent fallback (pinned v3.12.0 archive) and propagates `JSON_NOEXCEPTION=1` publicly,
so the JSON vocabulary compiles everywhere under `-fno-exceptions`. `std::string` and
nlohmann::json remain strictly cold-path tools — never on a producer or worker hot path.

Usage example (the same setup as the 1M-element stress test in `tests/core/core_test.cpp`):

```cpp
#include <cstdint>
#include <thread>

#include <nexigen/runtime/spsc_ring_buffer.hpp>

int main() {
    static nexigen::runtime::SpscRingBuffer<std::uint64_t, 8192> queue{};
    static constexpr std::uint64_t k_count = 1'000'000;
    std::uint64_t sent = 0;
    std::uint64_t received = 0;
    std::uint64_t order_violations = 0;
    std::uint64_t producer_retries = 0;
    std::uint64_t consumer_retries = 0;

    std::jthread producer{[&] {
        while (sent < k_count) {
            if (queue.try_push(sent).has_value()) {
                ++sent;
            } else {
                ++producer_retries; // BufferFull: wait-free, retry immediately
            }
        }
    }};
    std::jthread consumer{[&] {
        std::uint64_t expected = 0;
        while (expected < k_count) {
            std::uint64_t got = 0;
            if (queue.try_pop(got).has_value()) {
                if (got != expected) { ++order_violations; } // strictly increasing, no gaps
                ++expected;
            } else {
                ++consumer_retries; // BufferEmpty: wait-free, retry immediately
            }
        }
        received = expected;
    }};
    producer.join();
    consumer.join();
    return (sent == k_count && received == k_count && order_violations == 0) ? 0 : 1;
}
```

## 📡 `nexigen::chrono` API

Shared time primitives for the whole ecosystem (`include/nexigen/chrono/`, `src/chrono/`,
`tests/chrono/`). Link `nexigen::chrono` (alias of `nexigen_chrono`; it links `nexigen::core`
transitively — the error model stays in core). Hot paths remain inline, allocation-free and
lock-free; the compiled units are cold-path only.

* **`<nexigen/chrono/timestamp.hpp>`** — `Timestamp`, a trivially copyable 8-byte
  nanosecond instant from `clock_gettime(CLOCK_MONOTONIC_RAW)`. Total ordering,
  saturating subtraction, deadline arithmetic. `Timestamp::now()` returns
  `core::Result<Timestamp>` — a failed clock read is `SystemError`, never a silent zero.
* **`<nexigen/chrono/stamp_source.hpp>`** — `StampSource`: a producer-owned,
  single-cache-line monotonic nanosecond clock. `calibrate()` (cold, sleeps ~2 ms) samples
  the TSC↔nanosecond scale once on x86-64; the inline `sample()` hot path then costs a
  multiply-shift — no syscall — with a per-source clamp that never lets stamps regress and
  a `Timestamp::now()` fallback on other targets.
* **`<nexigen/chrono/timestamp.hpp>`** — `sample_utc_offset()` snapshots the
  `CLOCK_REALTIME − CLOCK_MONOTONIC_RAW` offset on cold paths; `utc_from_mono_ns()`
  converts a record stamp to UTC ns on the consumer thread (never `CLOCK_REALTIME` on
  the hot path).
* **`<nexigen/chrono/civil_time.hpp>`** — allocation-free UTC civil math: `CivilTime`,
  `days_from_utc_ns`, `civil_from_utc_ns` (Howard Hinnant's civil_from_days, correct for
  the pre-epoch negative domain), and `format_utc_iso8601_ns` rendering exactly
  `YYYY-MM-DDTHH:MM:SS.nnnnnnnnnZ` (30 chars + NUL into a caller-owned `char (&)[31]`,
  years clamped so the buffer can never overflow). No `gmtime_r`, no timezone or locale
  state.

## 📡 `nexigen::logging` API

Unified runtime configuration (`LoggerOptions` + `SpamProtectionConfig`) and wait-free anti-spam live in `<nexigen/logging/logger_options.hpp>`; see the API section below for per-sink usage. Every async sink carries the policy in its construction config: the per-shard token bucket defaults to `100000` messages/s with `Fatal` always passing, while repeat suppression is **opt-in** (`enable_repeat_suppression = false`) because enabling it adds one FNV hash (~70 ns) to every accepted record. Settings JSON configures both. A logger created with a `metrics::Meter` exposes `accepted`, `dropped.rate_limited`, `dropped.buffer_full`, `dropped.slot_exhausted`, `suppressed_repeat_total`, and `suppressed_rate_total`; `TelemetryCore` late-binds meter `logging`/`1` after the provider starts.

Zero-virtual logging built on the `concepts::Logger` structural contract (`set_level`/`level`,
the variadic `log(LogLevel, FormatWithLocation<Args...>, Args&&...) noexcept -> void` entry
point, the six convenience methods (`verbose`/`debug`/`info`/`warning`/`error`/`fatal`) with
implicit source-location capture, and `flush() -> Status`). Link `nexigen::logging`
(alias of `nexigen_logging`) and include what you use:

* **`<nexigen/logging/format_with_location.hpp>`** — `FormatWithLocation<Args...>`: the
  `consteval` wrapper pairing a compile-time-checked `std::format_string<Args...>` literal
  with the `std::source_location` of the *caller's* statement. Passing a bare literal is the
  normal shape; format/argument mismatches are build errors, not runtime paths.
* **`<nexigen/core/log_level.hpp>`** — `core::LogLevel` (`Verbose..Fatal, Off`, declared in
  severity order so relational `<` *is* the ordering), constexpr lowercase `to_string`,
  `from_string`, `to_json`/`from_json` (non-throwing under `JSON_NOEXCEPTION=1`) and a
  `std::formatter<core::LogLevel>` so `std::format("{}", core::LogLevel::Warning)` → `"warning"`.
  The runtime threshold is one relaxed-atomic cell per logger: `level()` is a snapshot, and
  a filtered call ends in ≈ 1 ns without touching the ring.
* **`<nexigen/logging/log_record.hpp>`** — `LogRecord<MessageCapacity = 128>`: the fixed
  192-byte `alignas(64)` trivially-copyable payload crossing the producer/consumer boundary —
  calibrated monotonic-ns stamp, cached `SYS_gettid` thread id, extracted source-location
  fields, and a **deferred format pack**: the raw literal pointer, a type-erased render
  callback, and serialized arguments in an inline blob (oversized string copies truncate,
  flagged; rendering happens on the consumer thread, never the producer).
* **`<nexigen/logging/settings.hpp>`** — cold-path single-file settings loader: merged
  `logging::Settings` (`LoggerOptions` + `loaded`/capacity flags +
  `core::SettingsDiagnostic` list), `load_logging_settings(core::SettingsPath, Settings&)`
  (one explicit file, empty path disables the file source, then `NEXIGEN_LOG_*` environment
  overrides), validated settings factories `make_validated_file_logger_config`/
  `make_validated_console_logger_config` (and the retained `initialize(const Settings&)`
  convenience overloads that validate internally), and
  `check_capacity<ShardCapacity, MaxThreads, MessageCapacity>`. The loader never runs on a
  producer path; diagnostics are data, not log calls.
* **`<nexigen/logging/null_logger.hpp>`** — `NullLogger`: the zero-cost stub; at `-O1+`
  nothing survives into the emitted code (objdump-pinned by the tests).
* **`<nexigen/logging/console_logger.hpp>`** — `ConsoleLogger<ShardCapacity = 128, MessageCapacity = 128, MaxThreads = 32>`:
  asynchronous wait-free plain-text sink; Verbose/Debug/Info → stdout, Warning and above →
  stderr, via raw `::write` (never `std::cout`/`printf`, which allocate). The consumer renders
  each deferred pack into a pre-allocated line scratch. Its `ValidatedConsoleLoggerConfig`
  (nested `LoggerPolicyConfig policy()` + canonical `worker_thread()`, built through its
  nested `Builder`) is declared in this header.
* **`<nexigen/logging/file_logger.hpp>`** — `FileLogger<ShardCapacity = 128, MessageCapacity = 128, MaxThreads = 32>`:
  asynchronous wait-free JSON-lines writer with a configurable background worker
  (canonical `worker_thread` CPU-only spec; nested `LoggerPolicyConfig policy` and
  `FileLogPolicy file`), lock-free windowed throttling with per-cause drop counters and
  automatic drop-summary records, and hitch-free Hourly/Daily/Custom directory rotation
  (`RotationSchedule` carries the full enum vocabulary: `to_string`/`from_string`/JSON/
  `std::formatter`). `max_file_size_bytes` adds optional size-based rotation: once the
  active file would exceed the limit, the writer continues in a numbered segment in the
  same period directory (`app.jsonl` → `app.1.jsonl` → `app.2.jsonl`); `0` keeps the
  previous single-file behaviour. Wall time is UTC ISO-8601 with nanoseconds,
  `CLOCK_REALTIME`↔`CLOCK_MONOTONIC_RAW` calibrated at init and re-sampled on
  rotation/flush.
* **`<nexigen/logging/composite_logger.hpp>`** — `CompositeLogger<Loggers...>`: variadic
  fan-out over a `std::tuple` with fold expressions, `get<Index>()`/`get<LoggerType>()`
  sub-logger access, no virtual dispatch; composites nest and the empty pack is valid.

**Hot-path rules:** each asynchronous logger pre-allocates a pool of `MaxThreads` (default 32)
per-thread SPSC shards; **up to 32 distinct producer threads** may log to one instance, and the
first call on a thread registers its shard once (thread-local slot; steady state never touches
a shared write index). An accepted enqueue — filter, stamp, argument pack, shard `try_push` —
measures ≤ 25 ns median with zero allocations (Release-gated; ADR 0073; the bench carries float +
`string_view` arguments); a filtered call ≈ 1 ns. Producers never block, spin, lock, or
format, and never notice the consumer or another thread's stall. Threads past the pool capacity
are dropped and counted. Cross-thread `set_level`/`level`/`dropped`/`pending`/`writer_*`
are relaxed **snapshots** — diagnostics and configuration, never synchronization.
`flush()` is a control-plane barrier **outside** the never-block guarantee: it waits until
every record accepted before the call is written across all shards (and `fsync`-ed for the
file sink).

Drop semantics — record methods return `void`; losses surface through the `dropped()`
snapshot and the in-stream drop summary:

| Counter | Meaning |
|---|---|
| `dropped().buffer_full` | the calling thread's shard ring was full; the record was not enqueued |
| `dropped().rate_limited` | throttle budget spent for the window (file sink); the next window opens with a drop-summary record reporting exact per-cause counts |
| `dropped().slot_exhausted` | more distinct producer threads than `MaxThreads`; extra threads' records are dropped (never blocking, never corrupting a registered shard) |

Anti-spam outcomes are **suppressed**, not dropped from the ring: `suppressed_repeat_total`
counts identical-message collapse (when enabled) and `suppressed_rate_total` counts the
per-shard token bucket. Both are always paired with a metric even when no log record is
emitted. The `dropped()` snapshot remains drop-only and unchanged.

Every public type carries the project serialization contract too: cold-path
`std::string to_string() const` + free `to_string(const T&)` for diagnostics (`Timestamp`,
`StampSource`, `CivilTime`, `LogRecord`, `DroppedStats`, the config structs, every logger,
and the ring itself).

Usage example (console + file in a composite, pinned writer, deferred-format calls from two
threads):

```cpp
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/composite_logger.hpp>
#include <nexigen/logging/console_logger.hpp>
#include <nexigen/logging/file_logger.hpp>

#include <thread>

int main() {
    using namespace nexigen::logging;
    using nexigen::core::LogLevel;

    // One static composite owns both sinks (static storage: the shard pools are
    // non-movable). initialize() is the pre-real-time phase: it calibrates
    // clocks and starts each logger's background writer thread.
    static CompositeLogger<ConsoleLogger<>, FileLogger<>> app{};

    LoggerPolicyConfig file_policy{};
    file_policy.initial_level = LogLevel::Info;
    FileLogPolicy file_log_policy{};
    file_log_policy.rotation.kind = RotationSchedule::Hourly;
    nexigen::runtime::ThreadSpec file_worker{};
    file_worker.set_cpus(nexigen::runtime::CpuSet::from_core_mask(0x1ULL));
    ValidatedFileLoggerConfig::Builder file_builder;
    file_builder.set_app_name("hil-demo")
        .set_base_dir("/tmp/hil-logs")
        .set_file_name("sim.jsonl")
        .set_policy(file_policy)
        .set_file(file_log_policy)
        .set_worker_thread(file_worker);
    const auto file_cfg = file_builder.build();
    const auto console_cfg = ValidatedConsoleLoggerConfig::Builder{}.build();
    if (!file_cfg || !console_cfg) { return 1; }
    if (!app.get<ConsoleLogger<>>().initialize(*console_cfg).has_value()) { return 1; }
    if (!app.get<FileLogger<>>().initialize(*file_cfg).has_value()) { return 1; }

    // One set_level call re-thresholds the whole tree...
    app.set_level(LogLevel::Info);
    // ...and per-sink policy stays available through the typed accessor:
    app.get<FileLogger<>>().set_level(LogLevel::Warning); // file keeps Warning+

    // Formats are checked at compile time; args pack into the record here and
    // render on the writer thread — never on this one:
    std::thread sim {[]{
        for (int tick = 0; tick < 1000; ++tick) {
            app.debug("Прямой вызов метода debug. Давление: {:.4f}", 0.0025);
            app.info("Level is {}", LogLevel::Warning); // enums format directly
        }
    }};
    app.error("actuator position drift"); // console + file

    sim.join();

    // Control plane: wait until everything accepted so far is durable
    // (never call this from the real-time producer path).
    if (!app.flush().has_value()) { return 1; }
    return 0;
}
```

### Running the `nexigen::logging` unit tests

All five GCC build modes (including portable Release) must report `100% tests passed`
(the numeric ≤ 25 ns latency gate is Release-only and applies on dedicated
hardware; ADR 0073; correctness runs everywhere).
The full local eight-cell matrix runs one cell at a time via
`scripts/run-test-matrix.sh -j 64` (`quality/test-matrix.tsv`).

Debug (development: `-g`, assertions, no numeric gates):

```bash
cmake -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
```

Release (production flags: `-O3 -march=native` + LTO; enables the latency gates):

```bash
cmake -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
ctest --test-dir build/release --output-on-failure
```

ThreadSanitizer (data-race check for the relaxed level/throttle/flush patterns):

```bash
cmake -B build/tsan -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DNEXIGEN_ENABLE_TSAN=ON
cmake --build build/tsan
ctest --test-dir build/tsan --output-on-failure
```

AddressSanitizer/UBSan (zero-allocation and fixed-buffer safety proof):

```bash
cmake -B build/asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DNEXIGEN_ENABLE_ASAN=ON
cmake --build build/asan
ctest --test-dir build/asan --output-on-failure
```

### `LoggerOptions` and anti-spam configuration

`LoggerOptions` is the validated settings request: it carries the sink root/level/size
limit, the requested capacities (`spsc_ring_buffer_capacity`, `message_capacity`,
`max_producer_threads`), `worker_poll_interval_us`, and `spam_protection`. Anti-spam is
opt-in:

```cpp
#include <nexigen/core/log_level.hpp>
#include <nexigen/logging/logger_options.hpp>

nexigen::logging::LoggerOptions opts{};
opts.log_root_directory = "/var/log/hil";
opts.initial_log_level = nexigen::core::LogLevel::Info;
opts.spsc_ring_buffer_capacity = 128; // must fit the logger's ShardCapacity
opts.message_capacity = 128;          // must fit MessageCapacity
opts.max_producer_threads = 32;       // must fit MaxThreads
opts.spam_protection.enable_repeat_suppression = true;
opts.spam_protection.max_messages_per_sec_per_shard = 100000;
opts.spam_protection.bypass_min_level = nexigen::core::LogLevel::Fatal;

// to_string / to_json / from_json / std::formatter for all types (mandates 9-11):
std::string diag = opts.to_string();
```

Wait-free runtime reconfiguration: `set_log_level(core::LogLevel)` and
`set_spam_protection_config(SpamProtectionConfig)` publish new thresholds/quotas through
relaxed atomics without blocking producers.

### Settings file and environment overrides

`<nexigen/logging/settings.hpp>` adds a cold-path loader for one explicit deployment file
plus `NEXIGEN_LOG_*` environment overrides. Precedence is deterministic: built-in defaults →
file → environment. A field absent from a higher-priority source inherits the
lower-priority value; a supplied file that exists but cannot be read returns `SystemError`,
malformed content records diagnostics and keeps the previous/default value, and a missing
file is not an error (`Settings::loaded` reports presence, not success).

```cpp
#include <nexigen/logging/settings.hpp>

nexigen::logging::Settings settings{};
const nexigen::core::Status loaded = nexigen::logging::load_logging_settings(
    nexigen::core::SettingsPath{"/etc/nexigen/logging.json"}, settings);

// Best effort: `settings` is always populated; diagnostics name every problem.
for (const auto& diagnostic : settings.diagnostics) {
    std::fputs(diagnostic.to_string().c_str(), stderr);
}
if (!loaded.has_value()) { /* decide whether to continue */ }

// Apply at initialization (also available: initialize(settings) overloads).
if (!logger.initialize(settings).has_value()) { return 1; }
```

Environment overrides: `NEXIGEN_LOG_LEVEL`, `NEXIGEN_LOG_DIR`,
`NEXIGEN_LOG_MAX_FILE_SIZE_BYTES`, `NEXIGEN_LOG_RING_CAPACITY`,
`NEXIGEN_LOG_MESSAGE_CAPACITY`, `NEXIGEN_LOG_MAX_PRODUCER_THREADS`. Invalid values become
diagnostics and leave the previous value intact. Background placement is app-level
(`app::Settings::background_cpus` mapped into a CPU-only `worker_thread` `ThreadSpec`);
legacy settings `worker_thread`, `core_mask`, `flush_cpu_affinity` and
`NEXIGEN_LOG_CPU_AFFINITY` are ignored by the logging loader. Logger configs compose
nested policies (`LoggerPolicyConfig`, `FileLogPolicy`) in their owning headers, use
canonical `worker_thread`/`main_thread` placement, and are pinned by
`quality/config-api.tsv` and `cmake/check_config_api.py` (ADR 0112, ADR 0114). Explicitly configured `spsc_ring_buffer_capacity`, `message_capacity` and
`max_producer_threads` are checked against the logger's compile-time limits
(`check_capacity<ShardCapacity, MaxThreads, MessageCapacity>`); defaults are never checked.
`SpamProtectionConfig` controls repeat suppression and the per-shard token bucket; both
are consumed by the current engine.

`worker_poll_interval_us` (default 1000, clamped to 50–100000) is the ceiling of the
background worker's idle sleep for `FileLogger` and `ConsoleLogger`. After a few failed
sweeps the worker sleeps 100 µs, doubling up to this ceiling, and raises its own timer
slack to half of it so idle wake-ups of many loggers pinned to the same core coalesce.
Raise it to cut context switches on shared logger cores; the shard rings must absorb
bursts for that long (default shard capacity 128), otherwise records count as
`buffer_full` drops.

## 📡 `nexigen::metrics` API

Header-only hot paths + compiled cold paths, C++23, no exceptions/RTTI, zero heap
allocation on recording and harvest paths. Link the `nexigen::metrics` (alias of
`nexigen_metrics`) STATIC target — it brings `nexigen_core`, `nexigen_runtime` and `nexigen_chrono`
transitively — and include what you use. Deep dive with copy-paste recipes:
[`docs/metrics-guide.md`](docs/metrics-guide.md); the narrative tour and traps:
[`docs/metrics.md`](docs/metrics.md); design context:
[`docs/architecture.md`](docs/architecture.md).

* **`<nexigen/metrics/policy_enums.hpp>`** — the policy vocabulary every instrument
  is templated on: `ConcurrencyPolicy` (`SingleThreaded` / `MultiThreaded`),
  `AccessPolicy` (`Readable` / `WriteOnly`), `ResetPolicy` (`Cumulative` /
  `ResetOnRead`) and `MetricKind`; `std::uint8_t`-backed with the standard enum
  trio (constexpr `to_string`/`from_string`, non-throwing `to_json`/`from_json`,
  `std::formatter`).
* **`<nexigen/metrics/concepts/metric_concept.hpp>`** — `concepts::Metric`
  (`static constexpr kind/concurrency/access/reset` + cold-path `to_string()`) and
  `concepts::ReadableMetric`. Read access is a compile-time member constraint
  (`requires (Access == AccessPolicy::Readable)`): a `WriteOnly` instrument has no
  `read()`/`snapshot()` — only the provider's harvester can observe it.
* **`<nexigen/metrics/counter.hpp>`, `<nexigen/metrics/gauge.hpp>`** — `inc()/add()`
  and `set()/add()/sub()` for `std::int64_t`/`double`. **Contract:** `SingleThreaded`
  uses plain storage and exactly one recording thread; `MultiThreaded` uses 33
  `alignas(64)` cells (32 exclusive `thread_local`-registered shards + one shared
  fallback) with relaxed `fetch_add` — wait-free, exact at any thread count.
* **`<nexigen/metrics/descriptive_statistics.hpp>`** — O(1), allocation-free online
  Welford moments (`count/min/max/mean/std`). `ResetOnRead` windows swap
  double-buffered banks per shard under a seq handshake: every `record()` lands in
  exactly one window. Past 32 recording threads the shared-fallback records are
  dropped and counted in `dropped_samples` — visible, never silent.
* **`<nexigen/metrics/explicit_histogram.hpp>`, `<nexigen/metrics/exponential_histogram.hpp>`** —
  `ExplicitBucketHistogram` (≤ 64 caller bounds, binary-search buckets) and
  `ExponentialHistogram` (scale 0–20, geometric base `2^(2^-scale)`, O(1) bitwise
  bucket mapping, loss-free coarsening for wide ranges). Both report
  `count/sum/min/max` and interpolated `p50/p90/p99/p99.9` snapshots.
* **`<nexigen/metrics/meter.hpp>`, `<nexigen/metrics/metric_provider.hpp>`** — the only
  creation path: `MetricProvider(config, sink)` → `get_meter(name, version)` →
  `create_counter/create_gauge/create_statistics/create_explicit_histogram/create_exponential_histogram`,
  each returning `core::Result<T*>` valid until the provider is destroyed. All
  storage is pre-allocated at construction (one aligned block; zero allocation
  during creation and harvesting). `ValidatedMetricProviderConfig` (built through its
  nested `Builder` or validated JSON/settings factory) exposes `collect_interval()` (ns;
  `0` disables the background thread), `background_cpus()` (harvester affinity pool),
  `capacity()` and `publish_unchanged()`. Control plane: `collect_now()`, `flush()`,
  `startup_status()`.
* **`<nexigen/metrics/null_metric_sink.hpp>`, `console_metric_sink.hpp`,
  `json_file_metric_sink.hpp`, `composite_metric_sink.hpp>`** — the sink contract
  (`concepts::MetricSink`: `on_event(const MetricBatchSnapshot&) noexcept` +
  `flush() noexcept`, both returning `core::Status`, no virtuals). `NullMetricSink`,
  `ConsoleMetricSink` (raw `::write` to a fd), `JsonFileMetricSink` (JSONL + UTC
  ISO-8601 stamps) and `CompositeMetricSink<Sinks...>` (tuple fan-out without
  short-circuit; construct with configured members, access via `get<Index>()` /
  `get<SinkType>()`).
* **`<nexigen/metrics/metric_snapshot.hpp>`** — fixed-size, trivially copyable
  snapshot values (`MetricIdentity`, `ScalarValue`, `StatisticsSnapshot`,
  `HistogramSnapshot`, `MetricRecord`, `MetricBatchSnapshot`) with inline
  `char[64]` names — the provider hands these to sinks by pointer, never
  allocating.

Usage example (provider → meter → instruments → windows → snapshot):

```cpp
#include <chrono>
#include <cstdio>
#include <nexigen/metrics/metric_provider.hpp>
#include <nexigen/metrics/null_metric_sink.hpp>   // or any sink

namespace metrics = nexigen::metrics;

int main() {
    metrics::NullMetricSink sink;                  // cold path, may allocate
    metrics::ValidatedMetricProviderConfig::Builder config_builder;
    config_builder.set_collect_interval(std::chrono::nanoseconds{50'000'000}); // 50 ms
    const auto config = config_builder.build();
    if (!config) { return 1; }
    metrics::MetricProvider provider{*config, sink};

    const auto meter = provider.get_meter("engine", "1.2.0");
    if (!meter) { return 1; }

    using metrics::ConcurrencyPolicy::MultiThreaded;
    using metrics::AccessPolicy::Readable;         // WriteOnly: no read()/snapshot()
    using metrics::ResetPolicy::ResetOnRead;

    const auto latency = (*meter)->create_statistics<MultiThreaded, Readable>(
        "latency");
    const auto ticks = (*meter)
        ->create_counter<MultiThreaded, Readable, ResetOnRead>("ticks");
    if (!latency || !ticks) { return 1; }

    // Wait-free, allocation-free hot path.
    for (int i = 0; i < 1000; ++i) {
        (*latency)->record(12.5 + (i % 100));
        (*ticks)->inc();
    }

    // Cold path: deterministic snapshots of the current window.
    const metrics::StatisticsSnapshot summary = (*latency)->read();
    const std::uint64_t delta = (*ticks)->read();   // window delta, resets
    std::printf("count=%llu mean=%.3f window_delta=%llu\n",
                static_cast<unsigned long long>(summary.count), summary.mean,
                static_cast<unsigned long long>(delta));
}
```

**Hot-path rules:** never call `to_string()`, `std::string`, `nlohmann::json` or
`std::format` from a recording path or a sink callback — they are diagnostics and
may allocate; branch on `Result` with `has_value()` / `*res` / `.error()`, never
`.value()`. Single-threaded instruments must not be harvested concurrently with
recording: use `collect_now()` on the recording thread or `MultiThreaded` (the
safe default when a background harvester runs). The Release build enables the
`NEXIGEN_METRICS_STRICT_LATENCY` median gates for the benchmark suites; Debug and
sanitizer builds are correctness-only.

## 📡 `nexigen::tracing` API

Causal telemetry for real-time loops: RAII spans, cross-thread context, and a
wait-free per-thread shard pool. Hot paths (`start_span`, `end()`, attributes,
status) are inline, lock-free, and allocation-free; the background consumer and
sink I/O are cold. Link `nexigen::tracing` (alias of `nexigen_tracing`) — it
brings `nexigen_core`, `nexigen_runtime` and `nexigen_chrono` transitively.

* **`<nexigen/tracing/tracer_provider.hpp>`** — the factory root and owner of the
  whole footprint (`~10 MiB` with the defaults — keep it in static or heap
  storage, never on the stack). `TracerProvider<ShardCapacity = 1024,
  MaxThreads = 32>` takes a `ValidatedTracerProviderConfig` (`background_cpus()`,
  `max_tracers()`, optional span-rate window, poll interval; built via its nested
  `Builder`, validated JSON or settings factory) and a sink;
  `initialize()` calibrates and starts the background consumer, and
  `get_tracer(scope)` is the only way to obtain a `Tracer`.
* **`<nexigen/tracing/tracer.hpp>`, `<nexigen/tracing/scoped_span.hpp>`** —
  `start_span(name, kind, parent = nullptr)` returns a non-movable `ScopedSpan`
  guard. Nested same-thread spans inherit the active parent automatically; pass
  an explicit `SpanContext` to link across a thread boundary. The guard ends the
  span on destruction; `set_attribute()`/`set_status()` mutate the inline record.
* **`<nexigen/tracing/span_context.hpp>`, `span_enums.hpp`, `span_record.hpp`** —
  the 8-byte trace/span id context, `SpanKind`/`SpanStatus`/`SamplingDecision`
  vocabularies (with the JSON/`std::format` trio), and the fixed-size drained
  record.
* **Sinks** — `ConsoleTraceSink` (one line per span), `JsonFileTraceSink`
  (JSONL with UTC ISO-8601 stamps), `ChromeTraceSink` (Perfetto-loadable JSON),
  `CompositeTraceSink<Sinks...>` (fan-out), and `NullTraceSink`.
* **Cross-process transport** — `ComTraceSink` publishes one 384-byte
  pointer-free `SpanFrame` per span over iceoryx2; link `nexigen::tracing_com`
  (only available with `NEXIGEN_ENABLE_COM=ON`). The frame carries the publisher
  identity (`app_id`, `pid`, `sequence`, `publish_ts_ns`) and `version` inline,
  source locations as pinned FNV-1a hashes (a 64-entry memo cache avoids
  rehashing repeated call sites), and up to four attributes. Delivery is
  `DiscardData` with counted drops; consumers drain by interval (no per-span
  event) and detect gaps from the sequence. Release x86-64 gates `on_event` at a
  400 ns median.
* **Flight recorder (`nexigen-traced`)** — built with `NEXIGEN_ENABLE_COM=ON`,
  drains the span service every `drain_interval_ms` (default 20 ms) into a
  `ring_capacity_records` RAM ring (default 65 536 ≈ 24 MiB, drop-oldest), and
  writes one versioned `incident_trace_<UTC>.nxtr` snapshot when the PHM
  recovery channel reports an incident (bounded by `max_dump_files`). Steady
  state writes 0 bytes/s; `SIGTERM` exits without a snapshot. See
  [`docs/trace-daemon.md`](docs/trace-daemon.md) for the config and the
  96-byte snapshot header.

```cpp
#include <nexigen/tracing/console_trace_sink.hpp>
#include <nexigen/tracing/tracer_provider.hpp>

int main() {
    static nexigen::tracing::ConsoleTraceSink sink{};
    const auto tracing_config = nexigen::tracing::ValidatedTracerProviderConfig::Builder{}.build();
    if (!tracing_config) { return 1; }
    static nexigen::tracing::TracerProvider<1024, 32> provider{*tracing_config, sink};
    if (!provider.initialize().has_value()) { return 1; }

    const auto tracer = provider.get_tracer("engine");
    if (!tracer) { return 1; }

    {
        auto step = (*tracer)->start_span("tick", nexigen::tracing::SpanKind::Internal);
        static_cast<void>(step.set_attribute("tick", 1));
        static_cast<void>(step.set_status(nexigen::tracing::SpanStatus::Ok));
    } // guard ends and enqueues the span

    return provider.flush().has_value() ? 0 : 1; // cold-path drain
}
```

The provider's drop accounting separates `rate_limited`, `buffer_full`, and
`slot_exhausted`; sampling decisions are not failures and are not counted.

## 📡 `nexigen::app` API

`nexigen::app` has two layers:

* **`Application<Policy>`** — the application facade. It owns the command line and settings
  bootstrap, the optional embedded time base, the transport `com::Node`, `TelemetryCore`,
  one meter with borrowed counter/gauge/histogram handles, up to sixteen event
  subscriptions, optional event outputs, optional PHM/SM/EM supervision, the run loop and
  the `SIGPIPE` guard.
* **`TelemetryCore<Policy>`** — the reusable kernel. It owns the time-base attachment, the
  logger, the metric provider, the tracer provider and the `signalfd` signal watcher.

Link `nexigen::app` (alias `nexigen_app`) — it brings logging, metrics, tracing and chrono
transitively. See [`docs/application.md`](docs/application.md) for the facade guide and
[`docs/telemetry-core.md`](docs/telemetry-core.md) for the kernel.

A stateless policy names the component types and supplies the three in-place emplacement
hooks; each receives the component's settings and the `TelemetryIdentity` (`app_name` and
canonical `app_id`):

```cpp
struct MyPolicy {
    using Logger = MyLogger;
    using MetricsSink = MyMetricsSink;
    using TraceSink = MyTraceSink;

    static nexigen::core::Status emplace_logger(
        std::optional<Logger>&, const nexigen::logging::Settings&,
        const nexigen::app::TelemetryIdentity&) noexcept;
    static nexigen::core::Status emplace_metrics_sink(
        std::optional<MetricsSink>&, const nexigen::metrics::Settings&,
        const nexigen::app::TelemetryIdentity&) noexcept;
    static nexigen::core::Status emplace_trace_sink(
        std::optional<TraceSink>&, const nexigen::tracing::Settings&,
        const nexigen::app::TelemetryIdentity&) noexcept;
};
```

The built-in policies live in `include/nexigen/app/policies/`: `ConsolePolicy`, `FilePolicy`
and `NullPolicy` are COM-free; `ComPolicy<A, B, C, D>` is COM-gated
(`BuiltInComPolicy` is the canonical `'I','C','E','X'` tag). A user-defined policy
includes the installed definitions-support header in the translation unit that instantiates
it; the library instantiates the built-in policies.

### `Application<Policy>`

`Application<Policy>` is heap-owned, non-copyable and non-movable, and follows an explicit
**create → declare → run → shutdown** lifecycle:

```cpp
#include <nexigen/app/application.hpp>
#include <nexigen/app/policies/console_policy.hpp>

using Policy = nexigen::app::policies::ConsolePolicy;

int main(int argc, char** argv) {
    auto created = nexigen::app::Application<Policy>::create(
        argc, argv, "demo", nexigen::app::TimeBaseMode::External);
    if (!created) { return 1; }
    if (!*created) { return 0; } // --help printed successfully
    auto app = std::move(*created);

    auto* ticks = app->counter("ticks");
    auto logger = app->logger();
    if (ticks == nullptr || !logger) { static_cast<void>(app->shutdown()); return 1; }

    const auto reason = app->run([&] {
        ticks->inc();
        (*logger)->info("tick {}", ticks->read());
        return true; // false requests a stop
    });
    const auto status = app->shutdown();
    return status && reason ? nexigen::app::exit_code(*reason) : 1;
}
```

* `Application::create(argc, argv, app_name, mode)` returns
  `core::Result<std::unique_ptr<Application>, ApplicationCreateError>`. It parses the
  standard options or builds defaults plus the documented narrow environment overrides,
  requires a canonical non-empty `app_id`, selects `TimeBaseMode::External` (default;
  attaches to a published base) or `Embedded`, sets `SIGPIPE` to `SIG_IGN`, creates the
  transport node, initializes `TelemetryCore`, prepares the event consumer set and
  constructs optional supervision when the snapshot `supervision.function_group` or the
  legacy `NEXIGEN_FUNCTION_GROUP` fallback is set (the snapshot group wins). A second live
  `Application` returns `Conflict`.
* Declarations between `create` and `run`: `counter(name, unit)`, `gauge(name, unit)` and
  `histogram(name, bounds, unit)` return provider-owned pointers (the meter is created
  lazily); `subscribe<T>(service, callback, ...)` attaches up to
  `Application::max_subscriptions` (16) event inputs on the `run()` thread;
  `publish<T>(service, ...)` returns a borrowed `EventProducer` whose headers carry
  `app_id`. A failed declaration is retained in `diagnostics()`, and `run()` returns
  `InvalidArgument` instead of starting partially declared.
* `run()` waits on the subscription set (100 ms timeout) and dispatches callbacks;
  `run(tick)` drains subscriptions then invokes `tick()` with no wait (the tick owns
  pacing). Both return `core::Result<StopReason>`; a `bool` tick returning `false` requests
  `StopReason::Requested`.
* `shutdown()` is idempotent: it drains tracing, metrics and the logger, detaches the time
  base and restores the previous `SIGPIPE` disposition. Component storage stays alive until
  the `Application` is destroyed, so previously issued handles remain memory-safe.
* Optional supervision (enabled by snapshot `supervision.function_group`, with the
  `NEXIGEN_FUNCTION_GROUP` environment as fallback; channel overrides from
  `supervision.json`) exposes `supervised()`, `report_checkpoint`, `report_health`,
  `report_ready`, `group_state` and `trigger`. `logger()` and `tracer_for(scope)` expose
  the policy-created handles; `diagnostics()` returns the retained declaration failures.

### `TelemetryCore<Policy>`

`TelemetryCore<Policy, TracerCapacity = 256, TracerThreads = 8>` is the heap-only kernel,
created exclusively through `make_telemetry_core<Policy, ...>()`:

```cpp
auto created = nexigen::app::make_telemetry_core<MyPolicy, 256, 8>();
if (!created) { return 1; }
auto core = std::move(*created);

nexigen::app::Settings settings{};
if (!core->initialize(settings).has_value()) { return 1; }
(*core->logger())->info("telemetry core ready");
const auto meter = core->meter("sim", "1.0");
const auto tracer = core->tracer_for("sim.loop");
const auto reason = core->run([] { /* one tick */ });
static_cast<void>(core->shutdown());
```

`initialize(const Settings&)` claims process-global signal ownership (a second core of any
policy returns `Conflict`), blocks `SIGINT`/`SIGTERM`/`SIGHUP`, attaches the required time
base, builds the chrono provider, logger, metric provider and tracer provider, and starts
the `signalfd` watcher. `run(Tick&&)` checks the time-base health and stop state each
iteration and returns the winning `StopReason`; `request_stop(StopReason)` records the first
cause. `shutdown()` is idempotent and flushes tracing → metrics → logger while keeping
storage alive. Accessors `logger()`, `metrics()`, `tracer()`, `chrono()`, `meter()` and
`tracer_for()` return `NotInitialized` before initialization or after shutdown; `chrono()`
is the documented reference accessor valid after successful initialization.

`StopReason` is `None`, `Requested`, `Sigint`, `Sigterm`, `Sighup` or `TimeBaseLost`.
`exit_code(StopReason)` maps graceful stops to `0`, `TimeBaseLost` to `75` and `None` to `1`.

### Command-line settings

`include/nexigen/app/command_line.hpp` provides the cold-path parser and
`command_line_usage()` returning the static usage text:

| Option | Meaning |
| --- | --- |
| `-s, --settings <dir>` | settings directory (absolute or relative); optional, empty disables the file source |
| `-lgl, --log-level <level>` | `verbose`, `debug`, `info`, `warning`, `error`, `fatal`, or `off` |
| `-an, --app-name <name>` | application name for telemetry |
| `-ai, --app-id <id>` | 1..16 characters from `A-Z`, `a-z`, `0-9`, `_` or `-` |
| `-h, --help` | print usage; short-circuits every other argument |

Accepted value forms are `--name value`, `--name=value`, `-name value`, `-namevalue`, and
`-name=value` (for example `-lgl=warning`). A standalone `--` ends option parsing;
positional arguments are rejected, and use `--name=value` when a value starts with `-`. The
directory may contain `logging.json`, `metrics.json`, `tracing.json`, `chrono.json`,
`supervision.json` and `application.json`. Application settings resolve in the fixed order
`built-in defaults -> snapshot/settings files (or built-in defaults when --settings is
absent) -> documented narrow environment overrides -> CLI overrides`. Without
`--settings`, the documented per-subsystem `NEXIGEN_*` overrides still apply (for example
`NEXIGEN_LOG_LEVEL`, `NEXIGEN_METRICS_COLLECT_INTERVAL_NS`,
`NEXIGEN_TRACING_MAX_TRACERS`, `NEXIGEN_CHRONO_CORE_MASK` and their documented module
peers); unrelated environment names are ignored, and the standalone metrics collection
interval remains one second unless an override selects another cadence.

`parse_command_line` returns `CommandLineOptions` or `CommandLineError` with one
`CommandLineDiagnostic` per finding. `make_app_settings_paths(options)` maps the settings
directory to `AppSettingsPaths` (the six explicit `core::SettingsPath` locations);
`apply_to(options, settings)` copies `app_name`, validates/assigns `app_id` and overwrites
`logging.options.initial_log_level` when `--log-level` was given. The complete pipeline is:

```cpp
nexigen::app::Settings settings{};
const auto paths = nexigen::app::make_app_settings_paths(*parsed);
const nexigen::core::Status loaded = nexigen::app::load_app_settings(paths, settings);
nexigen::app::apply_to(*parsed, settings); // CLI level wins even after a load error
```

`load_app_settings(const AppSettingsPaths&, Settings&, bool apply_environment = true)`
loads the six subsystem files into `nexigen::app::Settings` best-effort; the aggregate
carries `logging`, `metrics`, `tracing()`, `chrono`, `supervision`, `background_cpus` and
`app_id`. Passing `apply_environment = false` selects file-only mode (defaults plus the
supplied files, skipping every environment overlay and diagnostic); the execution manager
uses that mode to build child snapshots isolated from its own process environment. The
`CommandLineOptions` overload `load_app_settings(options, settings)` combines mapping,
loading and `apply_to`.

### Telemetry output, settings and run identity

Metrics and tracing settings carry an optional `sink` block next to their provider fields;
an empty `path` means "this source does not configure a sink" and is not an error. Chrono
settings carry `collect_interval_ns`, the worker thread spec, `kind`, `segment_name`,
`required_domains`, `stale_after_ns` and `holdover_ns`; sink construction is a policy
concern.

```json
// metrics.json
{ "collect_interval_ns": 1000000000,
  "sink": { "path": "/var/nexigen/runs/r1/controller/i1/metrics.jsonl", "append": true } }

// tracing.json
{ "max_tracers": 4,
  "sink": { "path": "/var/nexigen/runs/r1/controller/i1/traces.jsonl",
            "rotation": "None", "max_spans_per_window": 0, "window_ns": 0 } }
```

Sink fields merge field by field with provider fields; invalid types or unknown values
produce a settings diagnostic and keep the previous value; loading does not open or create
the file.

`include/nexigen/app/telemetry_layout.hpp` reads the fixed environment contract and resolves
output paths for launchers that cannot write settings:

| Variable | `RunIdentity` field |
| --- | --- |
| `NEXIGEN_RUN_ID` | `run_id` |
| `NEXIGEN_EXEC_DIR` | `run_dir` |
| `NEXIGEN_INSTANCE_ID` | `instance_id` |
| `NEXIGEN_INSTANCE_DIR` | `instance_dir` |

`load_run_identity()` fills only the present variables; the application name is supplied
separately (`--app-name` or `Settings::app_name`), never read as run identity. When
`NEXIGEN_INSTANCE_DIR` is unset and run directory, app name and instance id are present,
`derive_instance_dir(run_dir, app_name, instance_id)` produces
`<run_dir>/<app_name>/<instance_id>`. `validate_run_identity(identity)` accepts present ids
of 1–128 bytes from `A-Z`, `a-z`, `0-9`, `.`, `_`, `-` (rejecting `.`, `..` and `..`
substrings) and requires present directories to be POSIX-absolute; a completely empty
identity is valid.

`resolve_telemetry_paths(identity, explicit_metrics_path, explicit_traces_path, out)` (and
the settings overload taking `metrics::Settings`/`tracing::Settings`) fills `TelemetryPaths`
without I/O: a non-empty explicit sink path wins verbatim; otherwise a validated instance
directory yields `<instance_dir>/metrics.jsonl` and `<instance_dir>/traces.jsonl`;
otherwise the field stays empty and the policy chooses.

```cpp
nexigen::app::Settings loaded{};
if (!nexigen::app::load_app_settings(*parsed, loaded).has_value()) {
    return 1; // best-effort settings and diagnostics remain in `loaded`
}

const nexigen::app::RunIdentity identity = nexigen::app::load_run_identity();
nexigen::app::TelemetryPaths resolved{};
if (!nexigen::app::resolve_telemetry_paths(
        identity, loaded.metrics, loaded.tracing(), resolved).has_value()) {
    return 1; // invalid identity
}
loaded.metrics.sink.path = resolved.metrics; // empty stays empty
nexigen::tracing::Settings tracing = loaded.tracing();
tracing.sink.path = resolved.traces;
loaded.set_tracing(std::move(tracing));
// Pass `loaded` to Application/TelemetryCore initialization.
```

## 📡 `nexigen::exec` API

Process and suite supervision for HIL and multi-application benches. The library owns
the instance directory layout, generated settings, detached supervisors, `fork`/`exec`
with `setsid`, signal escalation, restart and impact policy, Function Group/state
integration, and the dedicated `execution_manager.jsonl` control log; the `nexigen-exec`
CLI is the front end. Link `nexigen::exec` (alias of `nexigen_exec`) — an INTERFACE
umbrella over `nexigen_exec_manifest`, `nexigen_exec_state_control` and
`nexigen_exec_supervision`; it brings `nexigen_app` and the lower modules transitively.

* **`<nexigen/exec/control/execution_manager.hpp>`** — `ExecutionManager::start()`,
  `start_suite()`, `stop()`, and `status()` over explicit run/instance/suite directories;
  `<nexigen/exec/control/start_options.hpp>` carries the stream location, settings
  source, child environment, CPU set, log-level override, and the generated settings
  snapshot directory/function group/time-base segment fields. The detached suite
  supervisor holds the manifest read-only, supervises the applications and writes
  `suite.json`, `suite-state.json` and `suite-exit.json`.

For every suite application attempt the execution manager writes a complete six-file
settings snapshot into `<run_dir>/<app>/<instance>/settings/` (`logging.json`,
`metrics.json`, `tracing.json`, `chrono.json`, `supervision.json`, `application.json`).
The selected `settings_path` files seed the snapshot without reading the execution-manager
process environment; the manager then points every log/metric/trace sink at the current
attempt artifact directory, records the effective `log_level` only in `logging.json`
(no automatic `NEXIGEN_LOG_LEVEL` export), writes the suite `time_base.segment` into
`chrono.json` while keeping client domains/timeouts, writes the application
`function_group` plus source overrides into `supervision.json`, and writes the resolved
`background_cpus` into `application.json`. The manager always appends
`--settings <instance_dir>/settings` after manifest arguments and `--app-name`/`--app-id`;
manifests must not repeat a manual `--settings` in `args` (a repeated flag still keeps the
last value, which is the manager snapshot). Application load precedence is
`defaults -> snapshot -> documented narrow env overrides -> CLI`; without `--settings`,
the same narrow environment overrides still apply and `supervision.function_group` from
the snapshot enables supervision ahead of the legacy `NEXIGEN_FUNCTION_GROUP` fallback.
Only the module-documented narrow variables (logging `NEXIGEN_LOG_*`, metrics
`NEXIGEN_METRICS_COLLECT_INTERVAL_NS`, tracing `NEXIGEN_TRACING_*`, chrono
`NEXIGEN_CHRONO_CORE_MASK`/`NEXIGEN_CHRONO_COLLECT_INTERVAL_NS`) override snapshot values
at child load; the execution-manager process environment never seeds the snapshot.
* **`<nexigen/exec/control/execution_manager_logging.hpp>`** — the dedicated JSONL
  execution-manager log (`execution_manager.jsonl`, app name `nexigen-exec`) and the
  control/logger thread-spec surface (`apply_execution_manager_thread_spec`,
  `describe_thread_apply_report`, legacy `apply_execution_manager_affinity`).
* **`<nexigen/exec/suite/suite_manifest.hpp>`**, **`<nexigen/exec/suite/suite_status.hpp>`** —
  the suite vocabulary: manifest parsing/validation, metadata/status records, deterministic
  suite and attempt paths (the former `suite_paths.hpp` and `suite_control.hpp` merged here).
* **`<nexigen/exec/instance/instance_settings.hpp>`**, **`<nexigen/exec/process/process_type.hpp>`**
  — concrete headers under `include/nexigen/exec/{control,suite,instance,process,resource,state}/`:
  instance control layout (merged from `instance_layout.hpp`), generated settings and
  settings digests, metadata (`resource.json`, `exit.json`), process types
  (`daemon`/`oneshot`), resource groups, and the state-dependent startup contract.

```bash
nexigen-exec start -- /opt/app --flag
nexigen-exec start --config /etc/nexigen/hil.json
nexigen-exec status /var/run/nexigen/app/1
nexigen-exec status --config /etc/nexigen/hil.json --json
nexigen-exec stop --suite-dir /var/run/nexigen/.suite/hil --grace 10
```

The Execution Manager, manifest schema and Function Group/state model are documented
in [`docs/exec.md`](docs/exec.md) and [`docs/exec-manifest.md`](docs/exec-manifest.md);
suite commands, restart semantics, artifact layout and execution-manager logging in
[`docs/exec-suite.md`](docs/exec-suite.md); the shared thread vocabulary in
[`docs/thread-management.md`](docs/thread-management.md).

## 📡 `nexigen::diagnostics` API

Interval timing for real-time loops: the cache-line-aligned `Stopwatch` (O(1)
lap/split tracking, zero-gap `restart()`, multi-unit elapsed queries) and the RAII
`ScopedStopwatch` scope guard with budget-overrun checks. Hot paths are `noexcept`,
zero-allocation, lock-free and atomic-free; only `to_string()` diagnostics compile
cold. Link the `nexigen::diagnostics` (alias of `nexigen_diagnostics`) STATIC
target — it brings `nexigen_core`, `nexigen_runtime` and `nexigen_chrono` transitively — and include
what you use.

```cpp
#include <nexigen/diagnostics/scoped_stopwatch.hpp>
#include <nexigen/diagnostics/stopwatch.hpp>
#include <cstdio>

int main() {
    using namespace nexigen::diagnostics;

    // Split timing: lap() measures one stage without stopping the run,
    // the total keeps counting the whole loop.
    Stopwatch stages{};
    stages.start();
    // ... stage work ...
    const std::uint64_t stage_ns = stages.lap();

    // Scope budget: the guard reports the scope's elapsed exactly once at
    // destruction, has_exceeded_budget() checks mid-scope without reporting.
    std::uint64_t tick_ns = 0;
    {
        ScopedStopwatch guard{tick_ns, /*budget_ns=*/40'000};
        // ... bounded tick body ...
        if (guard.has_exceeded_budget()) { /* overrun: take corrective action */ }
    }
    std::printf("stage=%llu ns tick=%llu ns\n",
                static_cast<unsigned long long>(stage_ns),
                static_cast<unsigned long long>(tick_ns));
}
```

Both types take an optional `nexigen::chrono::StampSource*` for calibrated-TSC
sampling (~3–5 ns per sample vs ~20–25 ns for the default `Timestamp::now()`)
and render cold-path diagnostics through `to_string()` / `std::format`. The
Release build enables the `NEXIGEN_DIAGNOSTICS_STRICT_LATENCY` median gates
(`start()` + `stop()` ≤ 100 ns default clock, ≤ 20 ns calibrated; guard
construct + destruct ≤ 20 ns calibrated); Debug and sanitizer builds are
correctness-only.

## 🧪 Runnable Examples

Self-contained executables demonstrating the public API end to end. They build by
default (`NEXIGEN_BUILD_EXAMPLES=ON`); pass `-DNEXIGEN_BUILD_EXAMPLES=OFF` at configure
time to exclude them entirely.

```bash
cmake -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
```

Run them directly from the build tree (the logging examples write to
`/tmp/nexigen-examples-logs/`, the settings loader examples to
`/tmp/nexigen-examples-logging-settings/` and
`/tmp/nexigen-examples-logging-settings-simple/`; the metrics pipeline example writes to
`/tmp/nexigen-examples-metrics/`; the tracing example writes to
`/tmp/nexigen-examples-tracing/`). The command-line settings example is the exception:
it writes `./nexigen-example-settings/` and `./nexigen-example-output/` relative to the
current working directory, so run it from the repository root (the runner script below
does this for you):

```bash
./build/debug/examples/core/ex_spsc_ring_buffer
./build/debug/examples/logging/ex_console_logger
./build/debug/examples/logging/ex_file_logger
./build/debug/examples/logging/ex_composite_logger
./build/debug/examples/logging/ex_logging_settings
./build/debug/examples/logging/ex_logging_settings_simple
./build/debug/examples/metrics/ex_counters_and_gauges
./build/debug/examples/metrics/ex_descriptive_statistics
./build/debug/examples/metrics/ex_histograms
./build/debug/examples/metrics/ex_metric_provider_and_sinks
./build/debug/examples/tracing/ex_nested_and_cross_thread_spans
./build/debug/examples/tracing/ex_perfetto_chrome_trace
./build/debug/examples/diagnostics/ex_stopwatch
./build/debug/examples/diagnostics/ex_stopwatch_histogram
./build/debug/examples/app/ex_app_lifecycle
./build/debug/examples/app/ex_app_cli_settings
./build/debug/examples/suite/ex_suite_app
./build-com/examples/integration/suite_2_apps/ex_generator
./build-com/examples/integration/suite_2_apps/ex_receiver
```

* **`ex_spsc_ring_buffer`** — a two-thread telemetry pipeline over
  `SpscRingBuffer<TelemetryPacket, 1024>`: wait-free `try_push`/`try_pop` with classified
  `BufferFull`/`BufferEmpty` outcomes (`has_value()` / `.error()`, never `.value()`),
  direct `std::format` output of `ErrorCode`, and a final `to_string()` queue summary.
* **`ex_console_logger`** — `ConsoleLogger<>` with several `std::jthread` producers across
  all six severities, runtime `set_level()` filtering, direct `LogLevel` formatting,
  `flush()`, and `dropped()` / `to_string()` diagnostics.
* **`ex_file_logger`** — `FileLogger<>` writing JSON lines with hourly rotation, CPU core
  pinning, a throttle budget, and a UTF-8 Cyrillic message; the example then reads the
  generated JSONL file back and verifies it.
* **`ex_composite_logger`** — `CompositeLogger<ConsoleLogger<>, FileLogger<>, NullLogger>`
  with global `set_level()` fan-out, per-sink configuration through `get<Type>()` /
  `get<Index>()`, multi-threaded logging, and one unified `flush()`.
* **`ex_logging_settings`** — the single-file settings pipeline: writes a temporary
  `logging.json`, applies `NEXIGEN_LOG_LEVEL`/`NEXIGEN_LOG_CPU_AFFINITY` environment
  overrides, loads the merged `logging::Settings` through `load_logging_settings`, initializes
  a `FileLogger` through `initialize(settings)`, flushes, and verifies the produced JSONL
  (debug level, at least two lines) on the cold path.
* **`ex_logging_settings_simple`** — the minimal version of the same flow: writes one
  small `logging.json`, loads it through an explicit `core::SettingsPath` (no environment
  overrides), initializes a `FileLogger` from the merged settings, logs a couple of
  records, flushes, and exits 0. Failures print the loader diagnostics and return a
  non-zero status.
* **`ex_counters_and_gauges`** — `MetricProvider`/`Meter` factory hierarchy with
  `SingleThreaded` vs `MultiThreaded` `Counter` and `Gauge` (`std::int64_t` + `double`),
  `Readable` `read()`/`snapshot()` vs `WriteOnly` worker-updated instruments harvested by
  the provider, `Cumulative` vs `ResetOnRead` delta windows, and `to_string()` diagnostics.
* **`ex_descriptive_statistics`** — a sensor/control loop recording measurements into
  `DescriptiveStatistics`: the Welford fixture pinned exactly (count/min/max/mean/std),
  visible non-finite rejection, `Cumulative` all-time vs `ResetOnRead` windowed statistics
  polled between ticks with multiple producers (exactly-once windows), and `to_string()` /
  `std::format` output with policy enums.
* **`ex_histograms`** — simulated task durations measured per-producer with
  `nexigen::chrono::StampSource` and recorded into both families: an
  `ExplicitBucketHistogram` with latency bounds `{10, 25, 50, 100, 250, 500, 1000}` ns and
  an `ExponentialHistogram` with automatic base-2 mapping across wide dynamic ranges;
  reports `count`/`sum`/`min`/`max` and `p50`/`p90`/`p99`/`p99.9` for both.
* **`ex_metric_provider_and_sinks`** — an end-to-end HIL telemetry pipeline: a
  `MetricProvider` with a 50 ms `collect_interval` and a `background_cpus` pool pinning
  the background harvester, a `CompositeMetricSink<ConsoleMetricSink, JsonFileMetricSink,
  NullMetricSink>` over configured members, concurrent producers across every instrument
  kind, and cold-path read-back verification of the JSONL batches written to
  `/tmp/nexigen-examples-metrics/telemetry_<pid>.jsonl`.
* **`ex_nested_and_cross_thread_spans`** — a `TracerProvider` with a console trace
  sink recording nested same-thread spans, a live span's context handed to a
  `std::jthread` worker whose explicit-parent child (and its own local grandchild)
  link across the thread boundary, the drained timeline printed to the console, and
  self-verification of every parent-child edge before exit (a deliberately broken
  check path is available via `--fail-demo`).
* **`ex_perfetto_chrome_trace`** — a `TracerProvider` with a `ChromeTraceSink`
  recording a nested and concurrent span workload, flush plus shutdown drain, and a
  sanity-checked Perfetto-loadable trace file at
  `/tmp/nexigen-examples-tracing/trace_<pid>.json` — open it at
  [ui.perfetto.dev](https://ui.perfetto.dev) to visualize the execution timeline.
* **`ex_stopwatch`** — the diagnostic stopwatch end to end: per-tick budget checks
  with `ScopedStopwatch` and `has_exceeded_budget()` against a calibrated budget
  (with an over-budget run summary), multi-stage `lap()` profiling printing each
  stage's duration with `lap_count()` / `last_lap_ns()` and the min/max endpoints
  plus the total vs the sum of stage laps, a `restart()` round closing a measured
  interval into a fresh one, and an out-argument guard writing a scope's elapsed
  into a caller's `std::uint64_t&`.
* **`ex_stopwatch_histogram`** — the cross-module pipeline from measurement to
  telemetry: a calibrated `StampSource` clocks two `ScopedStopwatch` probes whose
  light/heavy envelope derives strictly increasing geometric bucket bounds, then
  every measured tick runs inside a `ScopedStopwatch` whose sink records the elapsed
  nanoseconds straight into an `ExplicitBucketHistogram` created through the
  `MetricProvider`/`Meter` factory (a whole-run `Stopwatch` covers the phase). The
  console report prints count/sum/min/max, `p50`/`p90`/`p99`/`p99.9`, a per-bucket
  table with ASCII bars, and the cold-path `HistogramSnapshot::to_string()`
  diagnostic; the example self-verifies one sample per tick, bucket counts summing
  to the total, ordered percentiles and samples inside the whole-run measurement.
* **`ex_app_lifecycle`** — the minimal `TelemetryCore` flow in one direct `main`:
  an inline stateless `SimplePolicy` (console logger, metric sink, trace sink and chrono
  `NullSink`), `make_telemetry_core<SimplePolicy, 256, 8>()`, `initialize(Settings{})`
  with a local time-base segment, a log line, a counter created through `meter()`, a span
  through `tracer_for()`, three ticks, `request_stop(Requested)`, and `shutdown()` — no
  application class, no settings files and no signal helper.
* **`ex_app_cli_settings`** — the command-line settings flow: prepares
  `./nexigen-example-settings/` with `logging.json`, `metrics.json`, `tracing.json` and
  `chrono.json` (metrics and tracing set `collect_interval_ns`/`max_tracers` and sink
  paths under `./nexigen-example-output/`) and clears `./nexigen-example-output/` before
  parsing `-s/--settings`, `-lgl/--log-level`, `-an/--app-name`, `-ai/--app-id` and
  `-h/--help`, initializes `TelemetryCore<CliFilePolicy, 256, 8>` through
  `app::load_app_settings(options, loaded)` and `TelemetryCore::initialize(loaded)` with
  file-backed sinks, runs a fifteen-second paced workload (counter, gauge, periodic logs
  and one-second background metric batches) recorded as three nested traces — `startup`,
  `tick-loop` with per-batch Producer/Consumer children, and `shutdown` — and verifies the
  artifact floors (metric batches >= 10, distinct trace ids >= 3, parent-child edges >= 1,
  span kinds >= 2) in `app.jsonl`, `metrics.jsonl` and `traces.jsonl`. The example-local
  `--fail-demo` token (stripped before the standard parser) writes one malformed settings
  file so the run fails through the real settings-loading path — a diagnostic on stderr
  and a non-zero exit, for exercising the failure branch.
* **`ex_suite_app`** — the configurable multi-application suite demonstration
  application: one binary whose role (`worker`/`degrade`/`failure`) and crash intervals
  come from environment variables, launched under `nexigen-exec` from a suite manifest.
  Each instance writes all four telemetry streams and records one instrument of every
  metric kind (`ResetOnRead` with a one-second collection cadence and ~1–2 logs/s); the
  `degrade` role exits non-zero on its interval and the `failure` role aborts (SIGABRT).
  See the suite demonstration below for the orchestrated scenario.
* **`ex_generator`** / **`ex_receiver`** — the two-application integration
  demonstration (built only with `-DNEXIGEN_ENABLE_COM=ON`, which needs the Rust
  toolchain): `ex_generator` publishes one `DataSample` per second over `nexigen::com`
  with a `TraceHeader`, and `ex_receiver` subscribes and inherits the trace into its own
  spans; both publish their logs/metrics/traces to the three daemons through the iceoryx2
  sinks. See the integration runner below for the orchestrated scenario.

### Command-line settings example: example and cleanup

`examples/app/run_ex_app_cli_settings.sh` locates (or builds) `ex_app_cli_settings`,
runs it from the repository root under a 60-second `timeout`, and forwards extra
arguments plus the example's exit status:

```bash
./examples/app/run_ex_app_cli_settings.sh
./examples/app/run_ex_app_cli_settings.sh --log-level debug
```

The example generates:

- `./nexigen-example-settings/logging.json`, `metrics.json`, `tracing.json` and
  `chrono.json` — local settings written before the command line is applied.
- `./nexigen-example-output/app.jsonl`, `metrics.jsonl` and `traces.jsonl` — log records,
  metric batches and span records. The output directory is cleared on every run.

`examples/app/clean_ex_app_cli_settings.sh` removes both directories and succeeds when
they are already absent:

```bash
./examples/app/clean_ex_app_cli_settings.sh
```

Set `BUILD_DIR` to point the script at a non-default build tree.

The test configuration also registers `ex_app_cli_settings_help`, an
argument-driven smoke variant that runs `ex_app_cli_settings --help` and passes
when the command-line usage is printed and the exit status is 0.

### Suite demonstration: example and cleanup

`examples/suite/run_suite_demo.sh` builds (when needed) and starts a three-application
suite through `nexigen-exec`: a `worker` (`not_impact`) that runs until stopped, a
`degrade` instance that exits non-zero every `NEXIGEN_DEMO_EXIT_AFTER_S` seconds
(default 60) and is retried until its per-application budget is exhausted (suite becomes
`degraded`), and a `failure` instance that aborts every `NEXIGEN_DEMO_ABORT_AFTER_S`
seconds (default 300), triggering a whole-suite restart and, after the shared budget,
suite failure:

```bash
./examples/suite/run_suite_demo.sh
./build/tools/nexigen-exec status --config /tmp/opencode/nexigen-suite-demo/suite.json
./build/tools/nexigen-exec stop --config /tmp/opencode/nexigen-suite-demo/suite.json
```

The script generates the manifest, the run/control files, the per-attempt artifact
directories and `execution_manager.jsonl` under the demo root
(`/tmp/opencode/nexigen-suite-demo` by default, overridable via `NEXIGEN_DEMO_ROOT`).
Observe the timeline with `nexigen-exec status --json` and `execution_manager.jsonl`
(`retry_scheduled`, `suite_restart`); `suite-exit.json` records the final `failed` outcome
with reason `restart_exhausted`, and each instance's `exit.json` records an exit code for
the degrade instance and a signal for the failure instance.

`examples/suite/clean_suite_demo.sh` removes the demo root idempotently:

```bash
./examples/suite/clean_suite_demo.sh
```

Set `BUILD_DIR` to point the script at a non-default build tree. The interval knobs
`NEXIGEN_DEMO_EXIT_AFTER_S`, `NEXIGEN_DEMO_ABORT_AFTER_S`, `NEXIGEN_DEMO_RESTART_ATTEMPTS`,
`NEXIGEN_DEMO_RESTART_DELAY_S`, `NEXIGEN_DEMO_SUITE_RESTART_ATTEMPTS` and
`NEXIGEN_DEMO_SUITE_RESTART_DELAY_S` compress the scenario for a quick smoke run.

### Two-application integration example: example and cleanup

`examples/integration/suite_2_apps/run_suite_2_apps.sh` (requires
`-DNEXIGEN_ENABLE_COM=ON` and the Rust toolchain) starts the three telemetry daemons —
`nexigen-logd`, `nexigen-metricsd`, `nexigen-traced` — then `nexigen-exec` running a
suite that launches `ex_receiver` first and `ex_generator` second over `nexigen::com` with
cross-process trace propagation, CPU affinity (`EM` on cores 2-3, daemons on 4-5,
generator on 6-7, receiver on 8-9), and `debug` logging throughout:

```bash
./examples/integration/suite_2_apps/run_suite_2_apps.sh
./build-com/tools/nexigen-exec status --config /tmp/opencode/nexigen-suite-2-apps/suite.json
grep -E 'publish_cost|loan_cost' /tmp/opencode/nexigen-suite-2-apps/metrics/metrics_history.jsonl | tail
```

The script generates the manifest, daemon configs, and per-app settings under the demo
root (`/tmp/opencode/nexigen-suite-2-apps` by default, overridable via
`NEXIGEN_DEMO_ROOT`). Logs land in the demo root's `logs/` directory, metrics history in
`metrics/`, and the trace daemon's flight recorder in `traces/`.

`examples/integration/suite_2_apps/clean_suite_2_apps.sh` stops the daemons and removes
the demo root idempotently:

```bash
./examples/integration/suite_2_apps/clean_suite_2_apps.sh
```

Set `BUILD_DIR` to point the script at a non-default build tree.

### Simulation suite example: supervised crash and recovery

`examples/integration/simulation_suite/run_simulation_suite.sh` (requires
`-DNEXIGEN_ENABLE_COM=ON`) starts the three telemetry daemons, `nexigen-exec` running a
`Simulation` Function Group, `nexigen-sm` owning that group, and `nexigen-phmd`
supervising all three applications: a generator publishing ten-value vectors with a fresh
trace per vector, a healthy receiver, and a receiver that terminates every 15 seconds so
the platform has to raise it again.

```bash
BUILD_DIR=build-release-com \
  ./examples/integration/simulation_suite/run_simulation_suite.sh
./build-com/tools/nexigen-exec status --config /tmp/opencode/nexigen-simulation-suite/suite.json
tail -f /tmp/opencode/nexigen-simulation-suite/artifacts/simulation-suite/vector_receiver/1/attempt-0001/stdout.log
./examples/integration/simulation_suite/clean_simulation_suite.sh
```

The script generates the suite manifest, the State Manager manifest, the Platform Health
Management health manifest, and the daemon configs under the demo root. Receivers wake on
the generator's publish event instead of polling, and the generator pre-loans its next
sample; `NEXIGEN_SIM_SPIN=1` trades a core for the shortest wake-to-read path. The
measured effect of each step is documented in
[`docs/low-latency-guide.md`](docs/low-latency-guide.md).

Every example is also registered as a CTest smoke test (label `examples`): each must run
to completion and exit with status 0.

```bash
ctest --test-dir build/debug -L examples --output-on-failure
```

## 📄 License
Distributed under the **MIT License**. Created by Vasily Kovrigin.
