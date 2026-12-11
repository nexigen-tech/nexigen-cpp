/// @file
/// @brief Public wrapper for the custom-policy definitions unit.
///
/// A policy that is not built in includes this header in the one translation
/// unit that instantiates `Application<CustomPolicy>`. The definitions
/// themselves live in `src/app/application.cpp`; an installed package places
/// that file next to this wrapper as `nexigen/app/application_impl.cpp`.
///
/// @note Spec `app/compile-surface`, requirement "A user-defined policy is
///       supported through a documented definitions unit".
#pragma once

#if __has_include("application_impl.cpp")
#include "application_impl.cpp"
#else
// Source-tree fallback used by the in-repository examples.
#include "../../../src/app/application.cpp"
#endif
