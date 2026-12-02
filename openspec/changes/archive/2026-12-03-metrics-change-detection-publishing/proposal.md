# Proposal

## Why

The harvest/publish path pays two fixed costs on every collection even when nothing changed: `snapshot_locked` scans every slot of every pool (O(configured capacity), not O(occupied)), and the full batch of records is delivered to the sink each `collect_interval`. On an idle system the background harvester therefore rewrites a large, mostly-unchanged batch every period. Separately, the exponential histogram keeps a process-wide 8 MiB boundary table (`2^20` doubles) built with ~1M `std::pow` calls on first touch. These are the deferred "Change 3" performance items from `harden-metrics-registry-and-hot-path`, and they follow naturally now that the registry/locking hardening has landed.

## What Changes

- Add `MetricProviderConfig::publish_unchanged` (default `true`, preserving today's behavior). When `false`, a harvest publishes a record only for instruments whose value changed since the previous delivered batch, and reports per batch how many records were published and how many occupied instruments were omitted as unchanged.
- Make harvesting O(occupied) instead of O(capacity) by maintaining a compact occupied-slot list under the registry mutex (behavior-neutral: the delivered record set and ordering are unchanged).
- (Optional) Reduce the exponential-histogram boundary table's 8 MiB footprint and ~1M-`std::pow` first-touch latency without changing emitted bucket edges.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `metrics/metric-provider` — a new requirement for change-detection publishing (the `publish_unchanged` flag and the published/omitted accounting), which is the only spec-level behavior change. Occupied-slot harvesting and the boundary-table work are implementation-only and change no requirement.

## Impact

- **Code**: `include/nexigen/metrics/metric_provider.hpp`, `metric_provider_config.hpp`, `metric_batch_snapshot.hpp`, `src/metrics/provider.cpp`, `include/nexigen/metrics/exponential_histogram.hpp`, `tests/metrics/*`.
- **Performance / latency**: idle harvest drops from O(capacity) scan + full-batch delivery to O(occupied) scan + a near-empty batch; the recording hot path is unchanged.
- **Memory**: unchanged registry arenas; (optional) smaller boundary table.
- **Behavior**: default is unchanged (`publish_unchanged = true`). The new behavior is opt-in, so existing consumers see no difference unless they opt out.
