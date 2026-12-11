# Changelog

## Unreleased — install-public-surface

### Packaging: the installed public surface is the contract

`cmake --install` no longer ships `detail/` headers. A public header is now one that is
not under a `detail/` directory, the package installs exactly those (plus the documented
custom-policy definitions unit), and every installed header compiles on its own. The
gate is `cmake/check_detail_privacy.py` with the now-empty, shrink-only
`cmake/detail-api-baseline.tsv`; the decision record is
`docs/adr/0020-install-public-surface.md`.

Upgrading: code that included `nexigen/<module>/detail/<name>.hpp` directly must include
the promoted public path below. Names and namespaces are unchanged; there is no shim,
because a `detail/` header was never part of the installed API.

Promoted detail headers (old `detail/` path -> public path):

- `metrics` (11):
  - `nexigen/metrics/detail/change_detection.hpp` -> `nexigen/metrics/change_detection.hpp`
  - `nexigen/metrics/detail/instrument_facade.hpp` -> `nexigen/metrics/instrument_facade.hpp`
  - `nexigen/metrics/detail/instrument_helpers.hpp` -> `nexigen/metrics/instrument_helpers.hpp`
  - `nexigen/metrics/detail/layout.hpp` -> `nexigen/metrics/layout.hpp`
  - `nexigen/metrics/detail/probes.hpp` -> `nexigen/metrics/probes.hpp`
  - `nexigen/metrics/detail/seq_lock_bank.hpp` -> `nexigen/metrics/seq_lock_bank.hpp`
  - `nexigen/metrics/detail/sharded_scalar.hpp` -> `nexigen/metrics/sharded_scalar.hpp`
  - `nexigen/metrics/detail/thread_slot.hpp` -> `nexigen/metrics/thread_slot.hpp`
  - `nexigen/metrics/detail/welford.hpp` -> `nexigen/metrics/welford.hpp`
  - `nexigen/metrics/detail/json_writer.hpp` -> `nexigen/metrics/json_writer.hpp`
  - `nexigen/metrics/detail/registry_slot.hpp` -> `nexigen/metrics/registry_slot.hpp`

- `logging` (21):
  - `nexigen/logging/detail/affinity.hpp` -> `nexigen/logging/affinity.hpp`
  - `nexigen/logging/detail/arg_pack.hpp` -> `nexigen/logging/arg_pack.hpp`
  - `nexigen/logging/detail/async_worker.hpp` -> `nexigen/logging/async_worker.hpp`
  - `nexigen/logging/detail/bounded_sink.hpp` -> `nexigen/logging/bounded_sink.hpp`
  - `nexigen/logging/detail/console_sink.hpp` -> `nexigen/logging/console_sink.hpp`
  - `nexigen/logging/detail/file_sink.hpp` -> `nexigen/logging/file_sink.hpp`
  - `nexigen/logging/detail/fixed_text.hpp` -> `nexigen/logging/fixed_text.hpp`
  - `nexigen/logging/detail/format_param.hpp` -> `nexigen/logging/format_param.hpp`
  - `nexigen/logging/detail/iceoryx2_sink.hpp` -> `nexigen/logging/iceoryx2_sink.hpp`
  - `nexigen/logging/detail/json_writer.hpp` -> `nexigen/logging/json_writer.hpp`
  - `nexigen/logging/detail/level_control.hpp` -> `nexigen/logging/level_control.hpp`
  - `nexigen/logging/detail/log_service_shape.hpp` -> `nexigen/logging/log_service_shape.hpp`
  - `nexigen/logging/detail/logger_cold_path.hpp` -> `nexigen/logging/logger_cold_path.hpp`
  - `nexigen/logging/detail/logger_convenience.hpp` -> `nexigen/logging/logger_convenience.hpp`
  - `nexigen/logging/detail/logger_core.hpp` -> `nexigen/logging/logger_core.hpp`
  - `nexigen/logging/detail/producer.hpp` -> `nexigen/logging/producer.hpp`
  - `nexigen/logging/detail/record_sink_concept.hpp` -> `nexigen/logging/record_sink_concept.hpp`
  - `nexigen/logging/detail/rotation.hpp` -> `nexigen/logging/rotation.hpp`
  - `nexigen/logging/detail/rotation_scratch.hpp` -> `nexigen/logging/rotation_scratch.hpp`
  - `nexigen/logging/detail/spam_protection.hpp` -> `nexigen/logging/spam_protection.hpp`
  - `nexigen/logging/detail/spam_shard_state.hpp` -> `nexigen/logging/spam_shard_state.hpp`

- `tracing` (6):
  - `nexigen/tracing/detail/active_span_stack.hpp` -> `nexigen/tracing/active_span_stack.hpp`
  - `nexigen/tracing/detail/attribute_format.hpp` -> `nexigen/tracing/attribute_format.hpp`
  - `nexigen/tracing/detail/fnv1a_64.hpp` -> `nexigen/tracing/fnv1a_64.hpp`
  - `nexigen/tracing/detail/id_generator.hpp` -> `nexigen/tracing/id_generator.hpp`
  - `nexigen/tracing/detail/json_writer.hpp` -> `nexigen/tracing/json_writer.hpp`
  - `nexigen/tracing/detail/trace_context.hpp` -> `nexigen/tracing/trace_context.hpp`

- `app` (7):
  - `nexigen/app/detail/application_ports.hpp` -> `nexigen/app/application_ports.hpp`
  - `nexigen/app/detail/bootstrap_diagnostics.hpp` -> `nexigen/app/bootstrap_diagnostics.hpp`
  - `nexigen/app/detail/diagnostic_forwarder.hpp` -> `nexigen/app/diagnostic_forwarder.hpp`
  - `nexigen/app/detail/application_impl.hpp` -> `nexigen/app/application_impl.hpp`
  - `nexigen/app/detail/embedded_time_base.hpp` -> `nexigen/app/embedded_time_base.hpp`
  - `nexigen/app/detail/sigpipe_guard.hpp` -> `nexigen/app/sigpipe_guard.hpp`
  - `nexigen/app/detail/application_impl_definitions.hpp` -> `nexigen/app/application_impl_definitions.hpp`

- `com` (4):
  - `nexigen/com/detail/error_mapping.hpp` -> `nexigen/com/error_mapping.hpp`
  - `nexigen/com/detail/variable_payload_type.hpp` -> `nexigen/com/variable_payload_type.hpp`
  - `nexigen/com/detail/event_time_source.hpp` -> `nexigen/com/event_time_source.hpp`
  - `nexigen/com/detail/event_sequence_tracker.hpp` -> `nexigen/com/event_sequence_tracker.hpp`

- `chrono` (5):
  - `nexigen/chrono/detail/affinity.hpp` -> `nexigen/chrono/affinity.hpp`
  - `nexigen/chrono/detail/kalman2.hpp` -> `nexigen/chrono/kalman2.hpp`
  - `nexigen/chrono/detail/log_binding.hpp` -> `nexigen/chrono/log_binding.hpp`
  - `nexigen/chrono/detail/time_base_segment.hpp` -> `nexigen/chrono/time_base_segment.hpp`
  - `nexigen/chrono/detail/time_base_seqlock.hpp` -> `nexigen/chrono/time_base_seqlock.hpp`

- `core` (3):
  - `nexigen/core/detail/fault_injection.hpp` -> `nexigen/core/fault_injection.hpp`
  - `nexigen/core/detail/int128.hpp` -> `nexigen/core/int128.hpp`
  - `nexigen/core/detail/json_field.hpp` -> `nexigen/core/json_field.hpp`

- `synchro` (2):
  - `nexigen/synchro/detail/sync_clock.hpp` -> `nexigen/synchro/sync_clock.hpp`
  - `nexigen/synchro/detail/sync_faults.hpp` -> `nexigen/synchro/sync_faults.hpp`

- `hw` (1):
  - `nexigen/hw/detail/can/can_message_ring.hpp` -> `nexigen/hw/can/can_message_ring.hpp`

- `exec` (1):
  - `nexigen/exec/detail/control/start_report.hpp` -> `nexigen/exec/control/start_report.hpp`

Merged rather than promoted:

- `nexigen/exec/process/detail/sys_helpers.hpp` -> `nexigen/exec/process/sys_helpers.hpp` (the
  existing public facade now carries the definitions).

Other packaging changes:

- The custom-policy definitions unit is installed as `nexigen/app/application_impl.cpp`; its
  wrapper is the public header `nexigen/app/application_impl_definitions.hpp`.
- A COM-free package omits the COM-facing headers of `app`, `contracts` and `exec` instead of
  installing headers that include a `com` module it does not ship.
- The build-budget header-to-`.cpp` ceiling moves from 1.627 to 1.732 because the promoted
  helpers enter the public set; the 1.4 target and its date are unchanged.
