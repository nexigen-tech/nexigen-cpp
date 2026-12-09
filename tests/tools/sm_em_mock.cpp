// Test-only Execution Manager mock for nexigen-sm (change
// raise-aggregate-coverage, task 5.2). Answers StateCommand requests on the
// normal and emergency channels with a scripted outcome so the State Manager's
// pending-transition branches are exercised.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <thread>

#include <nexigen/com/node.hpp>
#include <nexigen/com/server.hpp>
#include <nexigen/com/service_name.hpp>
#include <nexigen/exec/state_ack.hpp>
#include <nexigen/exec/state_command.hpp>
#include <nexigen/exec/state_result.hpp>

namespace com = nexigen::com;
namespace exec = nexigen::exec;

namespace {

using Server = com::Server<exec::StateCommand, exec::StateAck>;

bool serve_one(Server& server, std::string_view scenario, std::uint64_t& count) {
    auto received = server.receive();
    if (!received.has_value() || !received->has_value()) {
        return false;
    }
    exec::StateAck ack{};
    if (count == 0U && scenario == "inprogress") {
        ack.accepted = 1U;
        ack.result = exec::StateResult::InProgress;
    } else if (count == 0U && scenario == "canceled") {
        ack.accepted = 1U;
        ack.result = exec::StateResult::OperationCanceled;
    } else if (count == 0U && scenario == "rejected") {
        ack.accepted = 0U;
        ack.result = exec::StateResult::OperationFailed;
    } else {
        ack.accepted = 1U;
        ack.result = exec::StateResult::Success;
    }
    static_cast<void>((*received)->send_copy(ack));
    ++count;
    std::printf("ack %s request_id=%llu\n", std::string(exec::to_string(ack.result)).c_str(),
                static_cast<unsigned long long>((*received)->payload().request_id));
    std::fflush(stdout);
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::fprintf(stderr,
                     "usage: sm_em_mock <inprogress|canceled|rejected|success> <seconds>\n");
        return 2;
    }
    const std::string_view scenario = argv[1];
    const auto duration = std::chrono::seconds{std::strtoll(argv[2], nullptr, 10)};
    if (duration <= std::chrono::seconds{0}) {
        return 2;
    }

    auto node = com::Node::create();
    if (!node) {
        std::fprintf(stderr, "node creation failed\n");
        return 2;
    }
    const auto command_name = com::ServiceName::create("Nexigen/EM/StateCommand");
    const auto emergency_name = com::ServiceName::create("Nexigen/EM/StateCommandEmergency");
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

    std::uint64_t count = 0U;
    std::printf("ready\n");
    std::fflush(stdout);

    const auto deadline = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < deadline) {
        const bool command = serve_one(*command_server, scenario, count);
        const bool emergency = serve_one(*emergency_server, scenario, count);
        if (!command && !emergency) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
    }
    std::printf("acks=%llu\n", static_cast<unsigned long long>(count));
    return 0;
}
