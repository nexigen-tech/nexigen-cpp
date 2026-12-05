// Split from app_test.cpp: nexigen::app stop-reason contract.

#include "app_test_support.hpp"

void test_stop_reason() {
    NX_CHECK(app::to_string(app::StopReason::None) == "none");
    NX_CHECK(app::to_string(app::StopReason::Requested) == "requested");
    NX_CHECK(app::to_string(app::StopReason::Sigint) == "sigint");
    NX_CHECK(app::to_string(app::StopReason::Sigterm) == "sigterm");
    NX_CHECK(app::to_string(app::StopReason::TimeBaseLost) == "time_base_lost");
    NX_CHECK(app::to_string(app::StopReason::Sighup) == "sighup");
    NX_CHECK(app::time_base_lost_exit_code == 75);
    NX_CHECK(app::exit_code(app::StopReason::Requested) == 0);
    NX_CHECK(app::exit_code(app::StopReason::Sigint) == 0);
    NX_CHECK(app::exit_code(app::StopReason::Sigterm) == 0);
    NX_CHECK(app::exit_code(app::StopReason::Sighup) == 0);
    NX_CHECK(app::exit_code(app::StopReason::TimeBaseLost) == 75);
    NX_CHECK(app::exit_code(app::StopReason::None) == 1);

    app::StopReason reason = app::StopReason::None;
    NX_CHECK(app::from_string("sigterm", reason));
    NX_CHECK(reason == app::StopReason::Sigterm);
    NX_CHECK(!app::from_string("bogus", reason));
    NX_CHECK(reason == app::StopReason::Sigterm);

    nlohmann::json json;
    app::to_json(json, app::StopReason::Sigint);
    NX_CHECK(json == "sigint");
    app::from_json(nlohmann::json("requested"), reason);
    NX_CHECK(reason == app::StopReason::Requested);
    app::from_json(nlohmann::json(7), reason);
    NX_CHECK(reason == app::StopReason::Requested);
    NX_CHECK(std::format("{}", app::StopReason::Sigterm) == "sigterm");
    NX_CHECK(std::format("{}", app::StopReason::Sighup) == "sighup");
    app::from_json(nlohmann::json("sighup"), reason);
    NX_CHECK(reason == app::StopReason::Sighup);
}

void run_app_stop_reason_suites() {
    run_suite("stop_reason", test_stop_reason);
}
