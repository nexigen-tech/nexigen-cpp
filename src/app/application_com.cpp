// Explicit instantiation of the application facade for ComPolicy.
#include "application.cpp"

#include <nexigen/app/detail/com_policy_impl.hpp>
#include <nexigen/app/policies/com_policy.hpp>

namespace nexigen::app {

template class Application<policies::ComPolicy<>>;

} // namespace nexigen::app
