# Tasks

## 1. Argument pack normalization and layout

- [x] 1.1 In `include/nexigen/logging/detail/arg_pack.hpp`, add
      `is_string_like_v` and `pack_type_t` mapping `std::string_view`,
      `const char*`, `char*`, `char[N]` and `const char[N]` to
      `std::string_view`; extend `Packable` to accept the char-array/pointer
      forms (still reject `std::string` and `std::span`).
- [x] 1.2 Add the compile-time `ArgLayout<MessageCapacity, Pack...>` helper:
      `scalar_slot()` = `align_up(max(8, sizeof(T)), 8)`, proportional
      `string_payload`, `string_slot`, offsets and `total`; keep the public
      `arg_offsets`/`arg_total` signatures and remove the old
      `MessageCapacity/2` string-slot calculation.
- [x] 1.3 Rework `pack_one`/`unpack_one` over pack types: bounded copy of
      `std::string_view`, `const char*` and `char[N]` content with the
      truncation flag; null `const char*` -> empty; scalars copy exactly
      `sizeof(T)`; no pointer is retained.
- [x] 1.4 Update `Producer::emit` to compute offsets, total and
      `render_impl` over `pack_type_t<std::remove_cvref_t<Args>>...` and to pass
      the layout's string payload capacity to `pack_one`; keep the
      `arg_total <= MessageCapacity` static assertion.
- [x] 1.5 Update Doxygen in `arg_pack.hpp`, `log_record.hpp` and
      `producer.hpp` for the normalized string types, wide-scalar slots,
      proportional string slots and the compile-time record size.

## 2. Drop accounting

- [x] 2.1 Add cumulative `rate_limited_total` and `buffer_full_total` to
      `core::ShardPoolState`, `throttled_total` to
      `logging::detail::SpamShardState`, and `slot_exhausted_pending` to
      `core::ShardPool::ExhaustedCell`; keep every cell `alignas(64)` and the
      existing `static_assert(sizeof(...) % 64 == 0)` checks.
- [x] 2.2 Update `Producer::bump`, `claim_slot` exhaustion and the token-bucket
      throttle path to increment the pending cell and the cumulative total with
      relaxed `fetch_add`; add `take_slot_exhausted_pending()` (CAS/claim) and
      `restore_slot_exhausted()`.
- [x] 2.3 Add `ShardPool::rate_limited_cumulative_total()`,
      `buffer_full_cumulative_total()` and `slot_exhausted_pending()`; keep
      `rate_limited_total()`/`buffer_full_total()` unchanged for tracing, and
      change `Producer::dropped()` to the cumulative accessors (including
      `throttled`). Add a cold `Producer::pending_dropped()` snapshot for tests
      and diagnostics; update `Iceoryx2Sink::dropped_delta()` to the monotonic
      total.
- [x] 2.4 Rework `emit_summary_if_needed` and `synthesize_flush_summary` to
      claim the pending per-shard cells with atomic exchange plus the claimed
      `slot_exhausted` count, and restore every claim when composing or an
      owner `try_push` fails.
- [x] 2.5 Stop `reset_adopted_state` from clearing `throttled_count` or any
      cumulative total; reset only the throttle/token windows and
      repeat-suppression state.
- [x] 2.6 Add `DroppedStats::throttled`, update `total()` and `to_string()`,
      add `std::formatter<DroppedStats>`, and declare/define non-throwing
      `to_json`/`from_json` in `include/nexigen/logging/dropped_stats.hpp` and
      `src/logging/dropped_stats.cpp`.

## 3. Tests

- [x] 3.1 `tests/logging/log_record_test.cpp`: `const char*` and `char[N]`
      arguments are copied, the source dies before rendering, and ASan reports
      no use-after-free; a string literal argument compiles; `long double`
      followed by `std::uint64_t` renders both; two `std::string_view`
      arguments fit the default 128-byte layout; truncation flag is set for
      oversized strings; compile-time record properties are asserted.
- [x] 3.2 `tests/logging/async_worker_test.cpp` and `producer_test.cpp`: one
      `slot_exhausted` reports exactly once across two flushes; pending cells
      reset while cumulative totals do not; a failed owner summary push
      preserves the counts; concurrent owner/worker summaries claim every drop
      once; a multi-shard snapshot sums both shards; `dropped()` never decreases
      after a summary.
- [x] 3.3 `tests/logging/suppression_test.cpp`/`spam_protection_test.cpp`:
      unreported `throttled_count` survives slot adoption and is reported once;
      `DroppedStats::throttled` and `suppressed_rate_total` agree; TSan run for
      the claim/restore and owner/consumer counter paths.
- [x] 3.4 `tests/logging/json_format_test.cpp`: `DroppedStats` `to_string()`,
      `std::format`, JSON round-trip and hostile-input behavior preserve all
      four counts.
- [x] 3.5 `tests/logging/latency_test.cpp`: accepted and metered medians stay
      <= 20 ns; the zero-allocation checks cover pack and drop paths.

## 4. Verification and docs

- [x] 4.1 Update Doxygen comments (`/// @brief`, `@param`, `@return`,
      `@tparam`) in every touched header under `include/`.
- [x] 4.2 Update `docs/articles/logging.md` (string/wide-scalar packing, drop
      accounting, monotonic `dropped()`); update `docs/architecture.md` only if
      the telemetry path diagram changes.
- [x] 4.3 Build and pass 100% of unit tests in Debug, Release
      (`-O3 -march=native -flto`, latency gates), TSan
      (`-DNEXIGEN_ENABLE_TSAN=ON`) and ASan (`-DNEXIGEN_ENABLE_ASAN=ON`).
- [x] 4.4 Run `clang-format` and `clang-tidy` on the changed sources.
- [x] 4.5 Run `openspec validate --strict fix-logging-arg-pack-and-drop-accounting`.
- [x] 4.6 Run `graphify update .` after the code changes.
