# Proposal

## Why

Two layering inversions have accumulated in the metrics config path. First, `MetricProviderConfig::validate()` and `to_string()` — semantic/ diagnostic methods, not serialization — live in `src/metrics/snapshot_format.cpp`, the cold-path JSON unit whose spec is "snapshot-format". Second, `validate()` calls `detail::registry_block_bytes`, which is defined in `src/metrics/provider.cpp` and reaches into that file's anonymous-namespace kind descriptor table (`kKindInfo`/`layout_bytes`), so the serialization unit transitively depends on the provider implementation just to validate a config.

## What Changes

- Extract the shared kind descriptor table (`KindInfo`, `kKindInfo`, `layout_bytes`, `registry_block_bytes`) into a header-only `detail` module, so both config validation and the provider use one source of truth without a `.cpp` dependency.
- Move `MetricProviderConfig::validate()`, `to_string()`, the free `to_string`, `to_json`, and `from_json` out of `snapshot_format.cpp` into a dedicated `src/metrics/metric_provider_config.cpp` (file-per-entity).
- Remove the now-duplicated anonymous-namespace copy from `provider.cpp` and use the shared header.

No behavior change: the validation result, the diagnostic text, and the JSON round-trip are identical.

## Capabilities

### New Capabilities

None — pure refactor.

### Modified Capabilities

None — see `skip_specs: true` in `.openspec.yaml`.

## Impact

- **Code**: new `include/nexigen/metrics/detail/kind_registry.hpp` (or extension of `detail/layout.hpp`), new `src/metrics/metric_provider_config.cpp`, edits to `src/metrics/snapshot_format.cpp` and `src/metrics/provider.cpp`. CMake needs no change (`src/metrics/*.cpp` is globbed with `CONFIGURE_DEPENDS`).
- **Performance / memory**: none.
- **Tests**: all existing suites pass unchanged; `openspec validate` stays clean.
