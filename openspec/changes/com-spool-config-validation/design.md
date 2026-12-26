# Design

## Context

See `proposal.md` — Why. Current `com::TelemetrySpoolConfig`:

- `include/nexigen/com/telemetry_spool_config.hpp` (70 lines): public fields
  `std::string path{}`, `std::uint64_t max_bytes{kDefaultTelemetrySpoolMaxBytes}`
  (16 MiB), `runtime::ThreadSpec worker_thread{}`; `validate()`, `to_string()`,
  `to_json`/`from_json`.
- `src/com/telemetry_spool_config.cpp`: `validate()` rejects `path.empty()`
  or `max_bytes < 128` (`kMinimumSpoolBytes = 128`), then returns
  `worker_thread.validate()`; `to_json` emits path/max_bytes and optional
  worker_thread when it has requests; `from_json` accepts partial objects,
  rejects wrong types/worker spec, ignores non-object; does not enforce
  path/budget emptiness/minimum.
- `TelemetrySpool::open(const TelemetrySpoolConfig&)` (`telemetry_spool.hpp`/
  `src/com/telemetry_spool.cpp`) validates config then opens file/worker;
  callers in `src/exec/control/execution_manager_metric_sink_com.cpp`,
  `tools/nexigen-metrics-bridge/src/bridge_runtime.cpp`,
  `tools/nexigen-phmd/main.cpp`, `tools/nexigen-chronod/chronod_telemetry.hpp`,
  `tools/nexigen-sm/sm_telemetry.hpp`, logging/metrics/tracing sinks/tests.
- Unified guardrail `quality/config-api.tsv`/`check_config_api.py` (wave 0,
  ADR 0114) supports module rule tables; JSON schema tooling (ADR 0109-0111/
  0113) supports owner generated validators/profiles/field coverage.

## Goals / Non-Goals

**Goals:**

- Uniform validated construction config for spool: immutable
  `ValidatedTelemetrySpoolConfig` in existing header, factory, centralized
  invariants, validated `TelemetrySpool::open` overload, raw compatibility.
- Register `telemetry-spool-config` external JSON dialect with schema/examples/
  profiles/generated validator/field coverage/conformance.
- Add unified guardrail com rows/rules and docs/ADR/traceability.
- Preserve spool behavior, errors, JSON parser behavior, on-disk format and
  hot paths; no new public headers.

**Non-Goals:**

- No change to spool file format (`telemetry-spool-format` v2), platform
  contracts, public headers count, `source_cpp`, CLI or runtime threads.
- No tightening of `from_json` semantic rejection (path/budget stay enforced by
  factory/open as today); no removal of raw config or open overload in this
  change; no changes to `com::ChannelConfig`/other com configs.

## Decisions

### D1. Validated type/factory

In existing `telemetry_spool_config.hpp`:

```cpp
class ValidatedTelemetrySpoolConfig {
public:
    [[nodiscard]] std::string_view path() const noexcept;
    [[nodiscard]] std::uint64_t max_bytes() const noexcept;
    [[nodiscard]] const nexigen::runtime::ThreadSpec& worker_thread() const noexcept;
    [[nodiscard]] std::string to_string() const;
private:
    ValidatedTelemetrySpoolConfig() noexcept = default;
    std::string path_;
    std::uint64_t max_bytes_{kDefaultTelemetrySpoolMaxBytes};
    nexigen::runtime::ThreadSpec worker_thread_;
    friend core::Result<ValidatedTelemetrySpoolConfig>
    make_validated_telemetry_spool_config(const TelemetrySpoolConfig&,
                                          std::string_view*) noexcept;
};
core::Result<ValidatedTelemetrySpoolConfig>
make_validated_telemetry_spool_config(const TelemetrySpoolConfig& cfg,
                                      std::string_view* failure_field = nullptr) noexcept;
```

No public data members/setters; copyable/movable immutable value; no JSON on
validated type (raw DTO owns `to_json`/`from_json`).

### D2. Centralized invariants and JSON compatibility

- Put rule helpers in `src/com/telemetry_spool_config.cpp` (or a private
  `src/com/telemetry_spool_validation.hpp` included only by existing `.cpp`;
  no new source file): `path` non-empty, `max_bytes >= 128`, then
  `worker_thread.validate()`; field tokens `path`/`max_bytes`/`worker_thread`;
  factory and legacy `validate()` call the same rules preserving exact
  acceptance/ErrorCode order.
- Leave `to_json`/`from_json` externally unchanged (path/max_bytes optional
  presence, wrong types/non-object unchanged target, optional worker_thread
  emitted only when requested). Structural validation via generated schema
  does not reject missing path/zero max_bytes before semantic factory/open,
  preserving parser behavior; schema `telemetry-spool-config` describes fields/
  types with `additionalProperties: true` and no required fields or min budget
  where from_json accepts them (document boundary between structural/semantic).

### D3. Open integration and callers

- Add `core::Status TelemetrySpool::open(const ValidatedTelemetrySpoolConfig& config) noexcept`
  using accessors directly without re-running config invariants; existing
  `open(const TelemetrySpoolConfig&)` validates via factory and delegates
  (preserve `InvalidArgument` vs `SystemError` behavior and degraded flag
  handling for file errors).
- Internal helpers/consumers (logging Iceoryx2 sink, metrics Iceoryx2 sink,
  metrics bridge, chronod/phmd/sm) build raw config then validate through
  factory/use validated open where natural; keep compatibility raw construction
  in tests where needed; no changes to spool JSONL/binary format or worker
  scheduling semantics.

### D4. JSON schema registration and coverage

- Add `quality/json-schemas.tsv` row `telemetry-spool-config` -> 
  `schemas/config/telemetry-spool-config.schema.json` (owner `com`, kind
  `config`, version 1, status `stable`, consumers `com,logging,metrics,tracing,
  tools`, ADR `0118-com-spool-config-api.md`); catalog +1 (current 19 -> 20;
  cumulative if after other waves).
- Schema draft 2020-12 object, properties path string/max_bytes integer
  (matching parser acceptance, no min beyond unsigned range; semantic min 128
  documented in description/factory), worker_thread $ref/thread spec,
  additionalProperties true; golden valid/invalid examples; `partial` profile
  row; generator emits `src/com/generated/json_schema_validation.hpp`
  (creating owner `com` generated output) with partial validator and updates
  production/test manifests; integrate generated structural validation in
  `from_json` with consumed results; field coverage manifest/probes/fixtures
  for emitter/parser/parser-partial paths; conformance/parity tests;
  `migration_candidates=0`.

### D5. Guardrail, capability, traceability, docs

- Extend `quality/config-api.tsv`/`check_config_api.py` with module `com`:
  `TelemetrySpoolConfig` 3 raw members (`path` path, `max_bytes` retention/
  budget, `worker_thread` placement) and `ValidatedTelemetrySpoolConfig`
  (`member=-`, role `validated-config`, ADR 0118); module rules validated
  factory; fixture test.
- Capability `com/spool-config-api` (4 requirements/16 scenarios), traceability/
  risk row (`standard`, floor 100.0, 16/16), ADR 0118
  (`0118-com-spool-config-api.md`), docs/agents/com-spool-config-api.md, updates
  to com/telemetry-spool/logging/metrics/tracing/metrics-bridge docs, quality-
  gates, architecture, glossaries, CHANGELOG, facts/overview/Russian doc/
  amendments.
- Expected facts after archive (cumulative): capabilities 231 -> 236,
  requirements 1 848 -> 1 871, scenarios 5 584 -> 5 676, ADRs 112 -> 117,
  archived 404 -> 409; headers 630 (577+53), source_cpp 274, CLI 23 unchanged.
