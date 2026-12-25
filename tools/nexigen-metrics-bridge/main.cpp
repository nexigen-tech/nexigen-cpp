// nexigen-metrics-bridge executable entry point.
#include "nexigen/tools/bridge/bridge_cli.hpp"

int main(int argc, char** argv) {
    return nexigen::tools::bridge::run_bridge_cli(argc, argv);
}
