// Split from json_schema_conformance_test.cpp: COM spool production validator mapping.
#pragma once

ProductionValidation validate_com_production(std::string_view schema_id,
                                             const nlohmann::json& document) {
    using com_failure = nexigen::com::generated_json_schema::ValidationFailure;
    if (schema_id == "telemetry-spool-config") {
        return run_typed_production<com_failure>(
            nexigen::com::generated_json_schema::validate_telemetry_spool_config, document);
    }
    return ProductionValidation{};
}

ProductionValidation validate_com_production_partial(std::string_view schema_id,
                                                     const nlohmann::json& document) {
    using com_failure = nexigen::com::generated_json_schema::ValidationFailure;
    if (schema_id == "telemetry-spool-config") {
        return run_typed_production<com_failure>(
            nexigen::com::generated_json_schema::validate_telemetry_spool_config_partial, document);
    }
    return ProductionValidation{};
}

ProductionValidation validate_chrono_or_com_production(std::string_view schema_id,
                                                       const nlohmann::json& document) {
    if (const ProductionValidation chrono_result = validate_chrono_production(schema_id, document);
        chrono_result.available) {
        return chrono_result;
    }
    return validate_com_production(schema_id, document);
}

ProductionValidation validate_chrono_or_com_production_partial(std::string_view schema_id,
                                                               const nlohmann::json& document) {
    if (const ProductionValidation chrono_result =
            validate_chrono_production_partial(schema_id, document);
        chrono_result.available) {
        return chrono_result;
    }
    return validate_com_production_partial(schema_id, document);
}
