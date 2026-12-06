# Spec Delta

## REMOVED Requirements

### Requirement: MetricProviderConfig deserialization uses safe nlohmann accessors

**Reason**: The provider configuration no longer carries a `worker_thread` spec
or prefers a legacy `core_mask`; it carries the application background pool.

**Migration**: Read `background_cpus` from the provider configuration and ignore
`worker_thread`/`core_mask`.

## ADDED Requirements

### Requirement: MetricProviderConfig reads the background pool safely

`MetricProviderConfig::from_json` SHALL read numeric fields with type checks,
SHALL read an optional `background_cpus` CPU array into the provider's background
pool, and SHALL ignore the legacy `worker_thread` object and `core_mask` value.
It SHALL clamp `collect_interval_ns` to a representable
`std::chrono::nanoseconds` range and SHALL leave unspecified capacities
unchanged.

#### Scenario: Background CPU array sets the pool

- **WHEN** `background_cpus` is present as a valid CPU array
- **THEN** the parsed provider config carries that set and other fields keep their current values

#### Scenario: Legacy core_mask is ignored

- **WHEN** only `core_mask` is present as an unsigned number
- **THEN** the background pool stays unchanged instead of deriving CPUs from the mask
