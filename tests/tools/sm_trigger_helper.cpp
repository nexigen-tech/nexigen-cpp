// Test-only TriggerIn client for the nexigen-sm daemon (change
// raise-aggregate-coverage, task 2.3). Sends one request to the standard
// Nexigen/SM/TriggerIn service and compares the arbitration result.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

#include <nexigen/com/pubsub/client.hpp>
#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/run_scope.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/contracts/trigger_request.hpp>
#include <nexigen/contracts/trigger_response.hpp>

namespace com = nexigen::com;

namespace {

void set_name(char* buffer, std::size_t size, std::string_view value) {
    std::snprintf(buffer, size, "%.*s", static_cast<int>(value.size()), value.data());
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: sm_trigger_helper <group> <target> <requester> <expected>\n");
        return 2;
    }
    auto node = com::Node::create();
    if (!node) {
        std::fprintf(stderr, "node creation failed\n");
        return 2;
    }
    auto scope = com::run_scope_from_env_if_present();
    if (!scope.has_value()) {
        std::fprintf(stderr, "invalid NEXIGEN_RUN_ID\n");
        return 2;
    }
    std::string service = "Nexigen/SM/TriggerIn";
    if (scope->has_value()) {
        auto derived = (*scope)->channel("SM/TriggerIn");
        if (!derived.has_value()) {
            std::fprintf(stderr, "service name rejected\n");
            return 2;
        }
        service = *derived;
    }
    const auto name = com::ServiceName::create(service.c_str());
    if (!name) {
        std::fprintf(stderr, "service name rejected\n");
        return 2;
    }
    auto client = com::Client<nexigen::contracts::TriggerRequest,
                              nexigen::contracts::TriggerResponse>::create(*node, *name);
    if (!client) {
        std::fprintf(stderr, "client creation failed\n");
        return 2;
    }
    nexigen::contracts::TriggerRequest request{};
    set_name(request.function_group, sizeof(request.function_group), argv[1]);
    set_name(request.target_state, sizeof(request.target_state), argv[2]);
    set_name(request.requester_id, sizeof(request.requester_id), argv[3]);

    const auto answer = client->call(request, std::chrono::milliseconds(3000));
    if (!answer) {
        std::fprintf(stderr, "trigger call failed\n");
        return 2;
    }
    const std::string result(nexigen::contracts::to_string(answer->result));
    std::printf("%s\n", result.c_str());
    return result == argv[4] ? 0 : 1;
}
