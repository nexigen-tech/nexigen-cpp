// nexigen-export — thin on-demand raw-session converter entry point.
#include "export_internal.hpp"

int main(int argc, char** argv) {
    return nexigen::exportc::run_export_cli(argc, argv);
}
