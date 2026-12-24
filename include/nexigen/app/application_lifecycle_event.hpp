// nexigen::app — application lifecycle phase event payload (shared contract).
#pragma once

#include <nexigen/contracts/application_lifecycle_event.hpp>

namespace nexigen::app {

using contracts::ApplicationLifecycleEvent;
using contracts::kApplicationLifecycleDetailBytes;
using contracts::kApplicationLifecycleEventVersion;
using contracts::kApplicationLifecycleNameBytes;
using contracts::to_string;
using contracts::to_json;
using contracts::from_json;

} // namespace nexigen::app
