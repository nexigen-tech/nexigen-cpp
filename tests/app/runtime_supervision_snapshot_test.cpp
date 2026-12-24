// COM-gated tests for supervision group-state snapshot reads through Application.
#include "app_test_support.hpp"
#include "runtime_supervision_support.hpp"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nexigen/app/application.hpp>
#include <nexigen/app/policies/console_policy.hpp>
#include <nexigen/com/pubsub/error.hpp>
#include <nexigen/contracts/sm_status_snapshot.hpp>

namespace {
namespace app = nexigen::app;
namespace com = nexigen::com;
using TestPolicy = app::policies::ConsolePolicy;
using TestApp = app::Application<TestPolicy>;
using namespace nexigen::app::test_support;

std::vector<const char*> args(std::initializer_list<const char*> values) {
    std::vector<const char*> out;
    out.reserve(values.size() + 1);
    out.push_back("app-runtime-supervision-test");
    for (const char* value : values) {
        out.push_back(value);
    }
    return out;
}

void test_supervision_absent_snapshot() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.set("AbsentSnapshotGroup");
    auto argv = args({"--app-id", "ABSENTSNAP", "--app-name", "absent_snapshot_app"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                   "runtime-absent-snapshot", app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    NX_CHECK(app->supervised());
    const auto state = app->group_state();
    NX_CHECK(!state.has_value());
    NX_CHECK(state.error() == com::Error::InvalidState);
    NX_CHECK(app->shutdown().has_value());
}

void test_supervision_stale_snapshot() {
    EnvGuard function_group{"NEXIGEN_FUNCTION_GROUP"};
    function_group.set("StaleSnapshotGroup");
    auto field = make_group_state_field("StaleSnapshotGroup");
    NX_CHECK(field.has_value());
    if (!field.has_value()) {
        return;
    }
    auto argv = args({"--app-id", "STALESNAP", "--app-name", "stale_snapshot_app"});
    auto created = TestApp::create(static_cast<int>(argv.size()), argv.data(),
                                   "runtime-stale-snapshot", app::TimeBaseMode::Embedded);
    NX_CHECK(created.has_value());
    if (!created.has_value() || !*created) {
        return;
    }
    auto app = std::move(*created);
    NX_CHECK(app->supervised());
    const auto fresh = app->group_state();
    NX_CHECK(fresh.has_value());
    auto stale = field->get();
    stale.mono_ns = 1U;
    NX_CHECK(field->set(stale).has_value());
    const auto state = app->group_state();
    NX_CHECK(!state.has_value());
    NX_CHECK(state.error() == com::Error::InvalidState);
    // @scenario sm/status-snapshot#Missing or stale snapshot reports unavailable
    NX_CHECK(app->shutdown().has_value());
}

} // namespace

int main() {
    run_suite("app_runtime_supervision_absent_snapshot", test_supervision_absent_snapshot);
    run_suite("app_runtime_supervision_stale_snapshot", test_supervision_stale_snapshot);
    std::printf("app runtime supervision snapshot: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
