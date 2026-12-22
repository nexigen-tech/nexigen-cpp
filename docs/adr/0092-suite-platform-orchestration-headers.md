# ADR 0092: Nested sink-settings headers raise the public-header ceiling

- **Status:** Accepted
- **Date:** 2026-12-22
- **Change:** `suite-platform-orchestration`
- **Decision:** The nested sink-settings schema introduces four public value
  types (`logging::FileSinkSettings`, `logging::Iceoryx2SinkSettings`,
  `metrics::Iceoryx2MetricSinkSettings`,
  `tracing::Iceoryx2TraceSinkSettings`) in their own snake_case headers under
  `include/nexigen/{logging,metrics,tracing}/` with out-of-line JSON and
  formatting definitions in matching `src/` translation units. Raise the
  recorded `public_headers` ceiling from 549 to **553** and lower the
  `header_ratio` ceiling from 1.376 to **1.373** (553 headers / 403 source
  translation units). The four headers are the documented typed configuration
  values required by `logging/logging-settings`, `metrics/metrics-settings` and
  `tracing/tracing-settings`; they carry no parser include and keep the JSON
  reachable surface unchanged.
- **Gates:** `python3 cmake/check_build_budget.py --root .`,
  `python3 tests/quality/spec_consistency_test.py --root .`,
  `python3 cmake/check_public_surface.py --root .`,
  `python3 cmake/check_header_size.py --root .`,
  `python3 cmake/check_architecture_docs.py --root .`.
