// Explicit instantiation of the application facade for FilePolicy.
// `application.cpp` holds the compiled member definitions; including it here
// makes the explicit instantiation see them without duplicating helper units.
#include "application.cpp"

#include <nexigen/app/detail/policies_impl.hpp>
#include <nexigen/app/policies/file_policy.hpp>

namespace nexigen::app {

template class Application<policies::FilePolicy>;

} // namespace nexigen::app
