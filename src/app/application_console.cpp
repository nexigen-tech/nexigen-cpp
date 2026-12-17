// Explicit instantiation of the application facade for ConsolePolicy.
// `application.cpp` holds the compiled member definitions; including it here
// makes the explicit instantiation see them without duplicating helper units.
#include "application.cpp"

#include <nexigen/app/detail/policies_impl.hpp>
#include <nexigen/app/policies/console_policy.hpp>

namespace nexigen::app {

template class Application<policies::ConsolePolicy>;

} // namespace nexigen::app
