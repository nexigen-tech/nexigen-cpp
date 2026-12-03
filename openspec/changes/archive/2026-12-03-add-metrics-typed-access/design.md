# Design

## Context

See `proposal.md` — Why. The relevant current state:

- `MetricRecord` is a `trivially_copyable`, fixed-size (4456-byte) struct with a raw union payload (`scalar`/`statistics`/`histogram`/`state`) whose active member is selected by `kind`. It is embedded in `MetricFrame` (cross-process wire format) and in the provider's pre-allocated harvest buffer, both of which require it to stay trivially copyable and fixed-size.
- `read()` returns a different type per instrument kind, so no generic consumer can hold a value uniformly.
- `MetricProvider` stores instruments type-erased (`SlotMeta` with a `harvest` thunk); there is no name-indexed lookup. The occupied-slot list (`occupied_[]` + `pool_base_`) already gives O(occupied) traversal.

Constraints (from `openspec/config.yaml`): `-fno-exceptions`/`-fno-rtti`, no allocation on hot paths, `trivially_copyable`/fixed-size record, file-per-entity, `detail::` for internals.

## Goals / Non-Goals

**Goals:**

- Type-safe access to a `MetricRecord`'s payload (no reading the wrong union member).
- A uniform `MetricValue` type that generic code can hold/visit.
- Name-indexed lookup of an instrument.

**Non-Goals:**

- No replacement of the union with `std::variant` (the record must stay trivially copyable and fixed-size for `MetricFrame` and the harvest buffer).
- No change to the wire format or existing `read()`/`snapshot()` signatures.
- No `MetricValue`-based rewrite of the hot path (the value type is cold-path only).

## Decisions

### D1. Type-safe `MetricRecord` accessors

Add four checked accessors plus a uniform `value()`:

```cpp
ScalarValue& scalar_value();            // requires kind == Counter || Gauge
StatisticsSnapshot& statistics_value(); // requires kind == DescriptiveStatistics
HistogramSnapshot& histogram_value();   // requires kind == ExplicitHistogram || ExponentialHistogram
StateValue& state_value();              // requires kind == State
MetricValue value() const;              // dispatches on kind
```

Each accessor rejects a mismatched `kind` by calling `std::abort()` unconditionally in every build (`-fno-exceptions` means the failure mode is a process abort rather than a thrown error, and the branch is cold-path so the check is cheap). `const` overloads mirror the non-`const` ones. The union, size, and `trivially_copyable` guarantee are unchanged. The `*_value()` suffix avoids a C++ name collision: a member function cannot share a name with the existing raw union data members (`scalar`, `statistics`, `histogram`, `state`).

### D2. `MetricValue` value type

A new header `include/nexigen/metrics/metric_value.hpp` declares a user-defined type publicly derived from `std::variant`, so it can carry the mandated member `to_string()` and `std::formatter` specialization while `std::visit`/`std::get` still accept it:

```cpp
namespace detail {
using MetricValueVariant = std::variant<
    std::uint64_t,       // Counter
    std::int64_t,        // Gauge (integer)
    double,              // Gauge (double)
    StatisticsSnapshot,  // DescriptiveStatistics
    HistogramSnapshot,   // Explicit/Exponential histograms
    StateValue           // State
>;
}

class MetricValue : public detail::MetricValueVariant {
public:
    using detail::MetricValueVariant::MetricValueVariant;
    [[nodiscard]] std::string to_string() const;
};
```

`value()` switches on `kind` and constructs the matching alternative. `MetricValue` provides `to_string()` + a free `to_string`, `to_json`/`from_json` (non-throwing under `JSON_NOEXCEPTION=1`, a tagged object `{"type":..., "value":...}`), and a `std::formatter` specialization, matching the project's mandates 9/10/11. A plain `using MetricValue = std::variant<...>` alias is rejected because an alias cannot have the required member `to_string()` and cannot legally specialize `std::formatter`. `StateValue` holds the state string so no allocation is needed for the state alternative.

### D3. `MetricProvider::find_metric(name)`

`find_metric(std::string_view name)` takes `registry_mutex_`, walks `occupied_[0..occupied_count_)` decoding each flat index via `pool_base_`, compares `identity.metric_name`, and on a match harvests that slot into a local `MetricRecord` (reusing `meta.harvest`), returning it. It returns `std::nullopt` when no occupied slot matches.

**Why a snapshot and not a live handle:** the instruments are type-erased; returning a `MetricRecord` snapshot reuses the existing harvest thunk and gives the consumer the typed accessors from D1 without a new per-instrument "value" thunk. The snapshot consumes a `ResetOnRead` window exactly like `read()`, which is documented.

## Risks / Trade-offs

- **[Mismatched access]** a wrong accessor call aborts the process in every build instead of reading a non-active union member. → Mitigation: the accessors are the type-safe entry point; direct union access remains only inside the library's own serialization code, which already switches on `kind`.
- **[Snapshot size]** `find_metric` returns a 4456-byte `MetricRecord` by value. → Mitigation: cold path only; the copy is trivial (memcpy).
- **[Window consumption]** `find_metric` consumes a `ResetOnRead` window. → Mitigation: documented; it mirrors `read()`/`snapshot()`.
- **[Serialization surface]** `MetricValue` adds another serialized type. → Mitigation: follows the existing tagged-object pattern in `snapshot_format.cpp`; covered by the round-trip test.

## Migration Plan

1. Add the typed accessors and `value()` to `MetricRecord`; build.
2. Add `metric_value.hpp` and its serialization in `snapshot_format.cpp`; build.
3. Add `MetricProvider::find_metric`; build.
4. Tests: typed-accessor rejection, `MetricValue` round-trip, and `find_metric` hit/miss.
5. Full matrix: Debug/Release/ASan/TSan, `nexigen_complexity_gate`, `graphify update .`, `openspec validate`.
