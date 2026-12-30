# Spec Delta

## REMOVED Requirements

### Requirement: COM error mapping folds into the error vocabulary header

**Reason**: `error.hpp` is now strictly transport-free; error-mapping declarations and definitions move into the private compiled backend seam, and `variable_payload_type.hpp` retires in favor of the transport-neutral seam header.
**Migration**: Callers keep using `com::Error`/`Result`/`Status` from `com/pubsub/error.hpp`; backend code owns the 27 error-mapping definitions privately, and no public header declares `map_error` or `namespace iox2`.

## ADDED Requirements

### Requirement: COM error mapping lives in the private backend seam

`com/error_mapping.hpp` remains retired. Its 27 `map_error` declarations and definitions SHALL live in private compiled backend units and SHALL NOT appear in `com/pubsub/error.hpp`, which SHALL stay transport-free with no `namespace iox2` forward declarations. `com/variable_payload_type.hpp` SHALL be retired and replaced by one transport-neutral seam header so the public header count stays 480 with zero-row `public-surface.tsv`.

#### Scenario: Old header stays removed and mapping moves behind backend

- **WHEN** `include/nexigen/com/error_mapping.hpp`, `include/nexigen/com/pubsub/error.hpp` and backend sources are inspected
- **THEN** the old header is absent, `error.hpp` is vocabulary-only with no `iox2` forward declarations or `map_error`, the 27 mappings remain in private compiled backend sources, and `variable_payload_type.hpp` is retired in favor of the seam header

#### Scenario: Error vocabulary header stays lightweight and backed

- **WHEN** `check_com_dependencies.py`, `check_json_free.py`, `check_public_surface.py` and standalone header compilation run
- **THEN** `error.hpp` remains vocabulary with neither `iox2/iceoryx2.hpp` nor `nlohmann/json.hpp` in its include closure, JSON-free count stays 219, public-surface remains 0 listed rows at 480 public headers, and the seam header introduces no unbacked public surface

#### Scenario: Error mapping behavior and source units stay identical

- **WHEN** COM error-mapping, vocabulary, service, event and field suites run
- **THEN** all 27 mapping overloads, switch arms, defaults and `noexcept` results match pre-change behavior, definitions stay compiled out-of-line, and `source_cpp` increases only by the two planned seam backend units (274 → 276)

#### Scenario: COM registries and CMake drop the retired paths

- **WHEN** `cmake/com-groups.tsv`, `cmake/public-surface.tsv`, CMake sources and active code are searched
- **THEN** no `com/error_mapping.hpp` or `com/variable_payload_type.hpp` row or include remains, `com-groups.tsv` has 64 rows all vocabulary, `public-surface.tsv` stays zero-row, and backend paths are selected exclusively by `NEXIGEN_COM_BACKEND`
