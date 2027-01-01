// nexigen-recd — thin process entry and signal glue.
#include "recd_options.hpp"
#include "recd_transport.hpp"

#include <csignal>
#include <cstring>

namespace nexigen::tools::recd {

void on_signal(int) {
    g_stop = 1;
}

} // namespace nexigen::tools::recd

int main(int argc, char** argv) {
    using namespace nexigen::tools::recd;
    if (argc > 1 && (std::strcmp(argv[1], "--help") == 0 || std::strcmp(argv[1], "-h") == 0)) {
        usage(stdout);
        return 0;
    }
    Options options{};
    if (!parse_options(argc, argv, options)) {
        usage(stderr);
        return g_parse_error_exit;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    return run(options);
}
