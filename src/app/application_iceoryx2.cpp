// Explicit instantiation of the application facade for Iceoryx2Policy.
#include "application.cpp"

#include <nexigen/app/policies/iceoryx2_policy.hpp>

namespace nexigen::app {

template class Application<policies::Iceoryx2Policy<>>;

} // namespace nexigen::app
