// nexigen::app — the compiled definitions unit.
//
// The member definitions of Application<Policy> live in the definitions-support
// header, because a custom policy must see them in its own translation unit.
// The library compiles this unit (and the built-in policy units include it) so
// the built-in instantiations keep their compiled home.
#include <nexigen/app/detail/application_impl_definitions.hpp>
