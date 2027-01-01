// nexigen-phmd — thin daemon entry point.
#include "phmd_options.hpp"
#include "phmd_state.hpp"

auto main(int argc, char* argv[]) -> int {
    using namespace nexigen::tools::phmd;
    Options options;
    const std::optional<int> parsed = parse_args(argc, argv, options);
    if (parsed.has_value()) {
        return *parsed;
    }
    return run_phmd(options);
}
