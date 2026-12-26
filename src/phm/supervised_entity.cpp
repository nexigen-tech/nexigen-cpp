// nexigen::phm — compiled helper for SupervisedEntity group-state listener
// creation (change coverage-debt).
#include <nexigen/phm/supervised_entity.hpp>

#include <string>

namespace nexigen::phm {

std::optional<com::FieldListener<nexigen::contracts::SmStatusSnapshot>>
SupervisedEntity::open_group_listener(com::Node& node, std::string_view service) noexcept {
    const std::string text(service);
    const auto name = com::ServiceName::create(text.c_str());
    if (!name) {
        return std::nullopt;
    }
    auto listener = com::FieldListener<nexigen::contracts::SmStatusSnapshot>::open(node, *name);
    if (!listener) {
        return std::nullopt;
    }
    return std::optional<com::FieldListener<nexigen::contracts::SmStatusSnapshot>>{
        std::move(*listener)};
}

} // namespace nexigen::phm
