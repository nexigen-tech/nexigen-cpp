# Tasks

## 1. Shared kind registry header

- [x] 1.1 Add `include/nexigen/metrics/detail/kind_registry.hpp` with the `KindInfo` struct, `constexpr kKindInfo` table (enum order + coverage `static_assert`), `inline layout_bytes`, and `inline registry_block_bytes`. Verify: `build-debug` compiles.

## 2. Dedicated config TU

- [x] 2.1 Add `src/metrics/metric_provider_config.cpp` and move `MetricProviderConfig::validate()`, `to_string()`, the free `to_string`, `to_json`, and `from_json` there from `snapshot_format.cpp`. Verify: `build-debug` compiles and `config_validation`/`provider_config` suites pass unchanged.

## 3. Provider uses the shared table

- [x] 3.1 In `src/metrics/provider.cpp`, remove the anonymous-namespace `KindInfo`/`kKindInfo`/`layout_bytes` copy and the `detail::registry_block_bytes` definition, and use `detail::kKindInfo`/`detail::layout_bytes` from the header. Verify: `capacity_limits` and `config_validation` pass unchanged, and the block-size validation still rejects the oversized configuration.

## 4. Verification

- [x] 4.1 Build and pass 100% of unit tests under Debug, Release, TSan, and ASan. Verify: 59/59 suites pass in each build.
- [x] 4.2 Run `nexigen_complexity_gate`, `openspec validate refactor-metrics-config-validation --strict`, and `graphify update .`. Verify: gate green, change valid, graph rebuilt.
