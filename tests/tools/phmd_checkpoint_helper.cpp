// Test-only checkpoint emitter for nexigen-phmd (change
// raise-aggregate-coverage, task 5.2): emits the configured checkpoint ids on
// one supervised process channel.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <thread>

#include <nexigen/com/pubsub/node.hpp>
#include <nexigen/com/pubsub/service_name.hpp>
#include <nexigen/phm/checkpoint.hpp>

namespace com = nexigen::com;
namespace phm = nexigen::phm;

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: phmd_checkpoint_helper <service> <id> [id...]\n");
        return 2;
    }
    auto node = com::Node::create();
    if (!node) {
        std::fprintf(stderr, "node creation failed\n");
        return 2;
    }
    const auto name = com::ServiceName::create(argv[1]);
    if (!name) {
        std::fprintf(stderr, "service name rejected\n");
        return 2;
    }
    auto emitter = phm::CheckpointEmitter::create(*node, *name);
    if (!emitter) {
        std::fprintf(stderr, "emitter creation failed\n");
        return 2;
    }
    for (int index = 2; index < argc; ++index) {
        const auto id = static_cast<std::uint32_t>(std::strtoul(argv[index], nullptr, 10));
        if (!emitter->emit(id).has_value()) {
            std::fprintf(stderr, "emit %u failed\n", id);
            return 1;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    std::printf("emitted=%d\n", argc - 2);
    return 0;
}
