# Design

## Context

See `proposal.md` — Why. The relevant current state:

- Three instruments keep an identical per-slot seqlock primitive: `StatsSlot` (`descriptive_statistics.hpp`), `HistogramSlot` (`explicit_histogram.hpp`), and the exponential-histogram slot. Each is `{ Payload bank[2]; std::atomic<std::uint32_t> seq{0}; std::atomic<std::uint8_t> active{0}; }` with `alignas(64)`, plus the same announce/publish/read/take functions and a `handshake_attempts = 64` retry budget.
- The handshake memory order is already fixed and correct: producer announces with `seq_cst` store (`marker + 1`), picks `active` with a relaxed load, applies the sample, and publishes with a release store (`marker + 2`); the harvester loads `seq` with `acquire`, reads the bank, issues `atomic_signal_fence(acq_rel)`, and re-checks `seq == before` before trusting the read.
- Six instruments repeat the same skeleton (policy constants, deleted copy/move, `MeterPasskey` ctor, `harvest_thunk`, `read()`/`snapshot()` gated by `requires(Access == Readable)`, `to_string`/free `to_string`/`std::formatter`/`to_json`, and the `static_assert` block). `detail/instrument_helpers.hpp` already centralizes `destroy_instrument`, `make_record`, `append_classification`, `classification_json`.
- `prometheus_render.cpp` keeps a private `Appender` (`raw/lit/ch/u64/i64/dbl/quoted`) whose number formatting uses `snprintf`; `core::FixedWriter` already provides the same bounds-checked appender with `std::to_chars` and `append_u64/append_i64/append_double`.

Constraints (from `openspec/config.yaml`): C++23, `-fno-exceptions`/`-fno-rtti`, no allocation on hot paths, explicit `std::memory_order`, `alignas(64)` shards, file-per-entity, `detail::` for internals.

## Goals / Non-Goals

**Goals:**

- One seqlock primitive (not three), with the exact existing memory-order contract documented in one place.
- One instrument skeleton (not six), so a new instrument adds only kind-specific code.
- Prometheus integer formatting switches to `std::to_chars` (the deferred "`to_chars` in Prometheus" item), staying byte-identical.

**Non-Goals:**

- No change to recording behavior, wire formats, latency gates, or memory layouts.
- No occupied-slot harvesting, change-detection publishing, or boundary-table work (that is the separate `metrics-change-detection-publishing` change).
- No `std::variant` payload in `MetricRecord` (keeps `trivially_copyable` and allocation-free guarantees).
- Not unifying the slot-array/merge logic — the three merges (Welford, bucket sum, exponential coarsening) differ enough that the per-slot handshake is the right seam.

## Decisions

### D1. `detail::SeqLockBank<Payload>` encapsulates only the per-slot handshake

Extract the duplicated `{ Payload bank[2]; seq; active; }` slot into a `detail/seq_lock_bank.hpp` template:

```cpp
template <class Payload> struct alignas(64) SeqLockBank {
    Payload bank[2]{};
    std::atomic<std::uint32_t> seq{0};
    std::atomic<std::uint8_t> active{0};
};
```

`Payload` is a small structural contract (documented, not a hard `concept`): the instrument supplies `read`/`clear` lambdas to the handshake, so a payload only needs a const read callable (e.g. `StatsBank::load_state`, `HistogramBank::load_view`) whose result is default-constructible (so a deferred slot yields an empty value), plus a `clear()` for the consuming path.

The handshake lives on the slot as three member functions:

- `record(apply)`: `seq.store(marker+1, seq_cst)` → `active.load(relaxed)` → `apply(bank[active])` → `seq.store(marker+2, release)`.
- `peek(read)`: stable-even-seq read of `bank[active]` (acquire + `atomic_signal_fence(acq_rel)` + re-check), returning the read value or an empty one on give-up.
- `take(read, clear)`: swap `active` (`acq_rel`), stable-even-seq read of the taken bank, `clear(bank[taken])` on success, with the `64`-attempt deferral budget when a stable sequence is never observed.

**Why per-slot and not per-array:** the slot-array aggregation (33 slots + fallback + merge) differs per instrument; the per-slot handshake is the identical, memory-ordering-critical part. Extracting only that keeps the change low-risk and the merge logic untouched.

**Alternative (full `SeqLockBank<Payload, Kind>` with the slot array too):** more code deleted, but the merge and fallback paths differ and would force a larger, harder-to-review abstraction. Rejected for this change; the slot array remains per-instrument.

### D2. CRTP `detail::InstrumentFacade` for the skeleton

A `detail/instrument_facade.hpp` CRTP base (`InstrumentFacade<Derived, Kind, ...>`) owns the registry-owned-shape contract that is truly identical across instruments:

- the four `static constexpr` policy values (`kind` from the template `Kind`, `concurrency`/`access`/`reset` from the template params);
- the deleted copy/move operations;
- the `MeterPasskey`-gated constructor;
- the registry-identity back-pointer (`identity_`).

The derived type supplies its storage, its recording surface, and its kind-specific `read()`/`snapshot()`/`to_string()`/`to_json()`/`harvest_thunk()`, plus the namespace-scope `static_assert` block. `read()`/`snapshot()` stay on the derived because their return type differs per kind (`std::uint64_t`, `HistogramSnapshot`, `StatisticsSnapshot`, `std::string_view`), and each keeps its `requires(Access == Readable)` constraint.

**Why not fold `harvest_thunk`/`to_string`/`to_json`/`static_assert` into the base:** `harvest_thunk` fills a kind-specific payload union arm, `to_string`/`to_json` differ in their type-name prefix and payload, and the `static_assert` block lives at namespace scope over a concrete instantiation. Moving those into the base would require a per-instrument `friend` declaration for a CRTP base calling derived-private hooks, and the fragment it would share — the `"(kind=" + classification + ", "` prefix — is already centralized in `detail::append_classification`. The base's members are reached from the derived through explicit `using` declarations (`using Base::kind;` etc.), the standard cure for the dependent-base name-lookup problem.

**Why CRTP and not composition:** the instrument must satisfy the structural `concepts::Metric`/`ReadableMetric` and expose `static constexpr` members on the public type itself, which CRTP provides without virtual dispatch (no RTTI).

**Alternative (`InstrumentFacade` as a non-template base with type erasure):** rejected — it would introduce virtual dispatch or erase the `kind` constant the concepts require.

### D3. Prometheus renderer switches integer formatting to `std::to_chars`

The Prometheus `Appender` in `prometheus_render.cpp` formats integers with `snprintf("%llu"/"%lld")` and doubles with `snprintf("%.17g")`. Switch the integer paths to `std::to_chars` (byte-identical to the `snprintf` output, but locale-free and vararg-free). The double path stays on `%.17g` (17 significant digits, the Prometheus/OpenMetrics round-trip convention) and the label path stays on its `",` `\`, `\n` escaping, because both are Prometheus-specific and differ from `core::FixedWriter`'s shortest-round-trip doubles and JSON escaping.

**Why not replace the whole `Appender` with `core::FixedWriter`:** `FixedWriter::append_double` emits `std::to_chars` shortest form (e.g. `0.1`) while Prometheus needs `%.17g` (e.g. `0.10000000000000001`), and `FixedWriter::append_escaped` is JSON escaping while Prometheus labels escape only three characters. Swapping them would change the emitted bytes, violating the byte-identical contract. The `Appender` stays as the Prometheus-specific renderer; only its integer formatting is de-duplicated onto `std::to_chars`, which is the actual "`to_chars` in Prometheus" debt from Change 3.

## Risks / Trade-offs

- **[Handshake regression]** reordering the memory-order calls in `SeqLockBank` could tear a window. → Mitigation: preserve the exact `seq_cst`/`release`/`acquire`/`atomic_signal_fence` sequence from the existing code, and keep the `exp_hist_windowed` exact-total-under-race test plus TSan as the guard.
- **[CCN gate]** the template extraction must not push any TU over the CCN budget. → Mitigation: extract, don't inline; the refactor is expected to *lower* the largest instrument CCN, and `nexigen_complexity_gate` is re-run.
- **[`alignas(64)` / size drift]** moving fields into a base/template must not change `sizeof` or alignment. → Mitigation: `static_assert(alignof(SeqLockBank<...>) == 64)` pins in each instrument header, and the existing `max_*_size` static asserts stay.
- **[Header churn]** many consumers include the six instrument headers. → Mitigation: keep the public type names and template signatures identical; only internals move to `detail/`.

## Migration Plan

1. Add `detail/seq_lock_bank.hpp`; migrate `explicit_histogram` first (simplest bank), then `descriptive_statistics`, then `exponential_histogram`; build + test after each.
2. Add `detail/instrument_facade.hpp`; migrate `counter`/`gauge` first (no seqlock), then the three seqlock instruments; build + test.
3. Switch the `prometheus_render.cpp` integer formatting to `std::to_chars`; run the daemon exposition tests.
4. Full matrix: Debug/Release/ASan/TSan, `nexigen_complexity_gate`, `graphify update .`, `openspec validate`.

Rollback: each step is an independent, behavior-preserving refactor; `git revert` per step.
