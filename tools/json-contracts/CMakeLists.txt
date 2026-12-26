# nexigen_json_contract_support — build-tree-only JSON schema descriptor
# validator (change json-schema-conformance; ADR 0109). Tool/test support only:
# no installed headers, no module rank row, never linked by production targets.

add_library(nexigen_json_contract_support STATIC
    src/json_schema_validator.cpp)
add_library(nexigen::tools::contracts ALIAS nexigen_json_contract_support)

target_include_directories(nexigen_json_contract_support PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(nexigen_json_contract_support PUBLIC
    nexigen_core nlohmann_json::nlohmann_json)
