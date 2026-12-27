// Split from json_schema_conformance_test.cpp: chrono production validator mapping.
#pragma once

ProductionValidation validate_chrono_production(std::string_view schema_id,
                                                const nlohmann::json& document) {
    using chrono_failure = nexigen::chrono::generated_json_schema::ValidationFailure;
    if (schema_id == "chrono-config") {
        return run_typed_production<chrono_failure>(
            nexigen::chrono::generated_json_schema::validate_chrono_config, document);
    }
    if (schema_id == "chrono-provider-config") {
        return run_typed_production<chrono_failure>(
            nexigen::chrono::generated_json_schema::validate_chrono_provider_config, document);
    }
    if (schema_id == "time-base-daemon-config") {
        return run_typed_production<chrono_failure>(
            nexigen::chrono::generated_json_schema::validate_time_base_daemon_config, document);
    }
    return ProductionValidation{};
}

ProductionValidation validate_chrono_production_partial(std::string_view schema_id,
                                                        const nlohmann::json& document) {
    using chrono_failure = nexigen::chrono::generated_json_schema::ValidationFailure;
    if (schema_id == "chrono-config") {
        return run_typed_production<chrono_failure>(
            nexigen::chrono::generated_json_schema::validate_chrono_config_partial, document);
    }
    if (schema_id == "chrono-provider-config") {
        return run_typed_production<chrono_failure>(
            nexigen::chrono::generated_json_schema::validate_chrono_provider_config_partial,
            document);
    }
    if (schema_id == "time-base-daemon-config") {
        return run_typed_production<chrono_failure>(
            nexigen::chrono::generated_json_schema::validate_time_base_daemon_config_partial,
            document);
    }
    return ProductionValidation{};
}
