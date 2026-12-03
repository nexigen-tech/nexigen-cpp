# Design

## Context

See `proposal.md` — Why. The current layout:

- `src/metrics/snapshot_format.cpp` defines `MetricProviderConfig::validate()`, `to_string()`, and the config's `to_json`/`from_json`, alongside the snapshot-type serialization.
- `src/metrics/provider.cpp` holds the kind descriptor table (`KindInfo`, `kKindInfo`) and `layout_bytes` in its anonymous namespace, and `detail::registry_block_bytes` (which `validate()` calls) in the `detail` namespace.
- `include/nexigen/metrics/metric_provider_config.hpp` declares `validate()` and `detail::registry_block_bytes`.

Constraints (from `openspec/config.yaml`): file-per-entity (`src/<module>/` beside the header), `detail::` for internals, no hot-path impact.

## Goals / Non-Goals

**Goals:**

- `snapshot_format.cpp` is pure snapshot serialization.
- Config validation/diagnostics/serialization live in the config's own translation unit.
- The kind descriptor table is a single header-only source of truth shared by validation and the provider.

**Non-Goals:**

- No change to validation semantics, diagnostic text, or JSON output.
- No change to `MetricRecord`, `MetricValue`, or any public API.

## Decisions

### D1. Header-only `detail::kind_registry`

Add `include/nexigen/metrics/detail/kind_registry.hpp` holding, all `inline`/`constexpr`:

- `struct KindInfo { std::size_t object_size; std::uint32_t MetricProviderConfig::*capacity; }`;
- `constexpr std::array<KindInfo, metric_kind_count> kKindInfo` (enum-order rows, with the `static_assert` on coverage);
- `inline std::uint64_t layout_bytes(...)` (the aligned block arithmetic);
- `inline std::uint64_t registry_block_bytes(const MetricProviderConfig&)`.

This makes the table usable from both `provider.cpp` and `metric_provider_config.cpp` with no `.cpp` dependency, and keeps the existing `detail::registry_block_bytes` declaration in `metric_provider_config.hpp` pointed at the inline definition.

**Why a new header rather than extending `layout.hpp`:** `layout.hpp` holds only sizing constants; the descriptor table is a distinct concern (kind → size + capacity member), and a dedicated header keeps `layout.hpp` constant-only.

### D2. `src/metrics/metric_provider_config.cpp`

Move `MetricProviderConfig::validate()`, `MetricProviderConfig::to_string()`, the free `to_string(const MetricProviderConfig&)`, `to_json`, and `from_json` here from `snapshot_format.cpp`. `validate()` keeps its exact logic and calls the inline `detail::registry_block_bytes`.

**Why move all five and not just `validate()`:** they are all config methods (file-per-entity), and leaving `to_json`/`from_json` behind would re-split the config across two translation units.

### D3. `provider.cpp` uses the shared table

Delete the anonymous-namespace `KindInfo`/`kKindInfo`/`layout_bytes` copy and the `detail::registry_block_bytes` definition; include `detail/kind_registry.hpp` and use `detail::kKindInfo`/`detail::layout_bytes` for `compute_layout` and arena carving.

## Risks / Trade-offs

- **[Header churn]** `kind_registry.hpp` includes `MetricProviderConfig`'s member-pointer type, so it must include `metric_provider_config.hpp`. → Mitigation: that header is already lightweight; the member-pointer type is the only coupling.
- **[CCN gate]** `validate()`/`compute_layout` move but don't grow. → Mitigation: re-run `nexigen_complexity_gate`.

## Migration Plan

1. Add `detail/kind_registry.hpp` with the table + layout + `registry_block_bytes`; build.
2. Add `metric_provider_config.cpp` with the five moved config functions; remove them from `snapshot_format.cpp`; build + run the config round-trip tests.
3. Switch `provider.cpp` to the shared table and drop its anonymous copy; build + run the capacity/config tests.
4. Full matrix: Debug/Release/ASan/TSan, `nexigen_complexity_gate`, `graphify update .`, `openspec validate`.
