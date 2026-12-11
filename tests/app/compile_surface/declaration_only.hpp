#pragma once

/// @file
/// @brief Reproducible fixture for the application facade declaration surface.
///
/// This is the committed prototype from the change's design: a translation
/// unit including only the public facade header must compile without the
/// runtime body. The dependency file is checked against the header-closure
/// budget by `cmake/check_header_closure.py`.
#include <nexigen/app/application.hpp>
