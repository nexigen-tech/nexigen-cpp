#include <nexigen/tools/can/eds_binding.hpp>

#include <format>

namespace nexigen::tools::can {

std::string EdsBinding::to_string() const {
    return std::format("EdsBinding(channel={}, node={}, path='{}')", channel, node, path);
}

} // namespace nexigen::tools::can
