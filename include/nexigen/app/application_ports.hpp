/// @file
/// @brief Type-erased attachment bases owned by the application runtime.
///
/// The public `Application` facade keeps its event templates in
/// `nexigen/app/application_events.hpp`; this compatibility header exposes the
/// polymorphic `detail::InputAttachment`/`detail::OutputAttachment` bases
/// declared beside the facade in `application.hpp` so definitions-support
/// consumers that name this header keep compiling.
///
/// @note Spec `app/compile-surface`, requirement "The application header
///       declares the facade and does not define the runtime".
#pragma once

#include <nexigen/app/application.hpp>
