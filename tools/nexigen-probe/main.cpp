// nexigen-probe executable entry point.
#include "nexigen/tools/probe/probe_cli.hpp"

int main(int argc, char** argv) {
    return nexigen::tools::probe::run_probe_cli(argc, argv);
}
