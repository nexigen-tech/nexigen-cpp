// Test-only Execution Manager mock for nexigen-sm (change
// raise-aggregate-coverage, task 5.2). Answers StateCommand requests on the
// normal and emergency channels with a scripted outcome so the State Manager's
// pending-transition branches are exercised.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string_view>
#include <thread>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/server.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/root_state_query.hpp>
#include <nexigen/contracts/state_ack.hpp>
#include <nexigen/contracts/state_command.hpp>
#include <nexigen/contracts/state_result.hpp>

namespace com = nexigen::com;

namespace {

using Server = com::Server<nexigen::contracts::StateCommand, nexigen::contracts::StateAck>;
using QueryServer =
    com::Server<std::monostate, nexigen::contracts::InitialRootStateTransitionResultResponse>;

struct Args {
    std::string_view scenario{};
    std::string_view root_mode{"success"};
    std::chrono::seconds duration{};
};

std::optional<Args> parse_args(int argc, char* argv[]) {
    if (argc < 3 || argc > 4) {
        std::fprintf(
            stderr, "usage: sm_em_mock <inprogress|canceled|rejected|success|verify_fail|run_fail> "
                    "<seconds> [success|invalid|failed|none]\n");
        return std::nullopt;
    }
    Args args{};
    args.scenario = argv[1];
    args.duration = std::chrono::seconds{std::strtoll(argv[2], nullptr, 10)};
    if (args.duration <= std::chrono::seconds{0}) {
        return std::nullopt;
    }
    if (argc == 4) {
        args.root_mode = argv[3];
    }
    return args;
}

nexigen::contracts::StateResult
configured_command_result(std::string_view scenario, std::string_view target, std::uint64_t count) {
    if (count == 0U && scenario == "inprogress") {
        return nexigen::contracts::StateResult::InProgress;
    }
    if (count == 0U && scenario == "canceled") {
        return nexigen::contracts::StateResult::OperationCanceled;
    }
    if (count == 0U && scenario == "rejected") {
        return nexigen::contracts::StateResult::OperationFailed;
    }
    if (scenario == "verify_fail" && target == "Verify") {
        return nexigen::contracts::StateResult::OperationFailed;
    }
    if (scenario == "run_fail" && target == "Run") {
        return nexigen::contracts::StateResult::OperationFailed;
    }
    return nexigen::contracts::StateResult::Success;
}

bool serve_command(Server& server, std::string_view scenario, std::uint64_t& count) {
    auto received = server.receive();
    if (!received.has_value() || !received->has_value()) {
        return false;
    }
    const nexigen::contracts::StateCommand& command = (*received)->payload();
    const nexigen::contracts::StateResult result =
        configured_command_result(scenario, command.target_state, count);
    nexigen::contracts::StateAck ack{};
    ack.accepted = result == nexigen::contracts::StateResult::OperationFailed ? 0U : 1U;
    ack.result = result;
    static_cast<void>((*received)->send_copy(ack));
    ++count;
    std::printf("ack %s target=%s request_id=%llu\n",
                std::string(nexigen::contracts::to_string(ack.result)).c_str(),
                command.target_state, static_cast<unsigned long long>(command.request_id));
    std::fflush(stdout);
    return true;
}

nexigen::contracts::StateResult root_result(std::string_view root_mode) {
    if (root_mode == "invalid") {
        return nexigen::contracts::StateResult::InvalidArgument;
    }
    if (root_mode == "failed") {
        return nexigen::contracts::StateResult::OperationFailed;
    }
    return nexigen::contracts::StateResult::Success;
}

bool serve_query(QueryServer& server, std::string_view root_mode, std::uint64_t& count) {
    auto received = server.receive();
    if (!received.has_value() || !received->has_value()) {
        return false;
    }
    nexigen::contracts::InitialRootStateTransitionResultResponse response{};
    response.result = root_result(root_mode);
    static_cast<void>((*received)->send_copy(response));
    ++count;
    std::printf("query %s\n", std::string(nexigen::contracts::to_string(response.result)).c_str());
    std::fflush(stdout);
    return true;
}

struct ChannelNames {
    std::string command{"Nexigen/EM/StateCommand"};
    std::string emergency{"Nexigen/EM/StateCommandEmergency"};
    std::string query{"Nexigen/EM/InitialRootStateTransitionResult"};
};

[[nodiscard]] bool resolve_channel_names(ChannelNames& names) {
    auto scope = com::run_scope_from_env_if_present();
    if (!scope.has_value()) {
        return false;
    }
    if (!scope->has_value()) {
        return true;
    }
    auto command = (*scope)->channel("EM/StateCommand");
    auto emergency = (*scope)->channel("EM/StateCommandEmergency");
    auto query = (*scope)->channel("EM/InitialRootStateTransitionResult");
    if (!command.has_value() || !emergency.has_value() || !query.has_value()) {
        return false;
    }
    names.command = *command;
    names.emergency = *emergency;
    names.query = *query;
    return true;
}

int run_servers(Server& command_server, Server& emergency_server, QueryServer* query_server,
                const Args& args) {
    std::uint64_t count = 0U;
    std::uint64_t query_count = 0U;
    std::printf("ready\n");
    std::fflush(stdout);

    const auto deadline = std::chrono::steady_clock::now() + args.duration;
    while (std::chrono::steady_clock::now() < deadline) {
        const bool command = serve_command(command_server, args.scenario, count);
        const bool emergency = serve_command(emergency_server, args.scenario, count);
        const bool query =
            query_server != nullptr && serve_query(*query_server, args.root_mode, query_count);
        if (!command && !emergency && !query) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    }
    std::printf("acks=%llu queries=%llu\n", static_cast<unsigned long long>(count),
                static_cast<unsigned long long>(query_count));
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    const std::optional<Args> args = parse_args(argc, argv);
    if (!args.has_value()) {
        return 2;
    }
    auto node = com::Node::create();
    if (!node) {
        std::fprintf(stderr, "node creation failed\n");
        return 2;
    }
    ChannelNames names{};
    if (!resolve_channel_names(names)) {
        std::fprintf(stderr, "invalid NEXIGEN_RUN_ID or service name\n");
        return 2;
    }
    const auto command_name = com::ServiceName::create(names.command.c_str());
    const auto emergency_name = com::ServiceName::create(names.emergency.c_str());
    if (!command_name || !emergency_name) {
        std::fprintf(stderr, "service name rejected\n");
        return 2;
    }
    auto command_server = Server::create(*node, *command_name);
    auto emergency_server = Server::create(*node, *emergency_name);
    if (!command_server || !emergency_server) {
        std::fprintf(stderr, "server creation failed\n");
        return 2;
    }

    std::optional<QueryServer> query_server{};
    if (args->root_mode != "none") {
        const auto query_name = com::ServiceName::create(names.query.c_str());
        if (!query_name) {
            std::fprintf(stderr, "query service name rejected\n");
            return 2;
        }
        auto created = QueryServer::create(*node, *query_name);
        if (!created) {
            std::fprintf(stderr, "query server creation failed\n");
            return 2;
        }
        query_server.emplace(std::move(*created));
    }
    return run_servers(*command_server, *emergency_server, query_server ? &*query_server : nullptr,
                       *args);
}
