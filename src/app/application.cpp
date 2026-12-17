// nexigen::app — the compiled definitions unit.
//
// The member definitions of Application<Policy> live in the definitions-support
// headers, because a custom policy must see them in its own translation unit.
// The library compiles this unit (and the built-in policy units include it) so
// the built-in instantiations keep their compiled home. Core lifecycle
// definitions, optional instrument definitions and the public event templates
// are all included so an explicit instantiation covers the complete facade.
#include <nexigen/app/application_events.hpp>
#include <nexigen/app/detail/application_impl_definitions.hpp>
#include <nexigen/app/detail/application_instruments_definitions.hpp>
