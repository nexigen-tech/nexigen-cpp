// Split from app_test.cpp: nexigen::app stop-reason contract.

#include "app_test_support.hpp"

#include <nexigen/app/time_base_mode.hpp>

void test_stop_reason() {
    NX_CHECK(app::to_string(app::StopReason::None) == "none");
    NX_CHECK(app::to_string(app::StopReason::Requested) == "requested");
    NX_CHECK(app::to_string(app::StopReason::Sigint) == "sigint");
    NX_CHECK(app::to_string(app::StopReason::Sigterm) == "sigterm");
    NX_CHECK(app::to_string(app::StopReason::TimeBaseLost) == "time_base_lost");
    NX_CHECK(app::to_string(app::StopReason::Sighup) == "sighup");
    NX_CHECK(app::time_base_lost_exit_code == 75);
    // @scenario app/runtime#Exit code maps the stop reason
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
    // @scenario app/application#Reason formats directly
    NX_CHECK(std::format("{}", app::StopReason::Sigint) == "sigint");
    NX_CHECK(std::format("{}", app::StopReason::Sigterm) == "sigterm");
    // @scenario app/application#SIGHUP reason formats and parses
    NX_CHECK(app::to_string(app::StopReason::Sighup) == "sighup");
    NX_CHECK(std::format("{}", app::StopReason::Sighup) == "sighup");
    NX_CHECK(app::from_string("sighup", reason));
    NX_CHECK(reason == app::StopReason::Sighup);
    app::from_json(nlohmann::json("sighup"), reason);
    NX_CHECK(reason == app::StopReason::Sighup);

    // @scenario app/application#Reason round-trips through JSON
    struct ReasonCase {
        app::StopReason value;
        std::string_view text;
    };
    constexpr ReasonCase kReasons[] = {
        {app::StopReason::None, "none"},     {app::StopReason::Requested, "requested"},
        {app::StopReason::Sigint, "sigint"}, {app::StopReason::Sigterm, "sigterm"},
        {app::StopReason::Sighup, "sighup"}, {app::StopReason::TimeBaseLost, "time_base_lost"},
    };
    for (const ReasonCase& entry : kReasons) {
        nlohmann::json encoded;
        app::to_json(encoded, entry.value);
        NX_CHECK(encoded.get<std::string>() == entry.text);
        app::StopReason decoded = app::StopReason::Requested;
        app::from_json(encoded, decoded);
        NX_CHECK(decoded == entry.value);
        NX_CHECK(app::to_string(entry.value) == entry.text);
        NX_CHECK(app::from_string(entry.text, decoded));
        NX_CHECK(decoded == entry.value);
    }

    // TimeBaseMode pair (ADR 0033): round trip through the compiled unit so
    // the COM-free build scores the definition too.
    app::TimeBaseMode mode = app::TimeBaseMode::External;
    nlohmann::json mode_json;
    app::to_json(mode_json, mode);
    NX_CHECK(mode_json == "external");
    app::from_json(nlohmann::json("embedded"), mode);
    NX_CHECK(mode == app::TimeBaseMode::Embedded);
    app::from_json(nlohmann::json(7), mode);
    NX_CHECK(mode == app::TimeBaseMode::Embedded);
}

void run_app_stop_reason_suites() {
    run_suite("stop_reason", test_stop_reason);
}
