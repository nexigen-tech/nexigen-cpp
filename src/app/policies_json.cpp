// nexigen::app — compiled JSON definitions for the policy identities.
//
// Declared in policies/*.hpp with <nlohmann/json_fwd.hpp> (ADR 0033); the
// definitions live here so a consumer that includes a policy header never
// compiles the parser. The policies are stateless, so the pair carries only
// the type tag.
#include <nlohmann/json.hpp>

#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/app/policies/file_policy.hpp>
#include <nexigen/app/policies/null_policy.hpp>

namespace nexigen::app::policies {

void to_json(nlohmann::json& j, const ConsolePolicy&) {
    j = nlohmann::json{{"type", "ConsolePolicy"}};
}

void from_json(const nlohmann::json&, ConsolePolicy&) noexcept {}

void to_json(nlohmann::json& j, const FilePolicy&) {
    j = nlohmann::json{{"type", "FilePolicy"}};
}

void from_json(const nlohmann::json&, FilePolicy&) noexcept {}

void to_json(nlohmann::json& j, const NullPolicy&) {
    j = nlohmann::json{{"type", "NullPolicy"}};
}

void from_json(const nlohmann::json&, NullPolicy&) noexcept {}

} // namespace nexigen::app::policies
