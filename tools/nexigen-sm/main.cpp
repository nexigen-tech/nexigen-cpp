// nexigen-sm — thin daemon entry point.
#include "sm_options.hpp"
#include "sm_state.hpp"

auto main(int argc, char* argv[]) -> int {
    using namespace nexigen::tools::sm;
    Options options;
    const std::optional<int> parsed = parse_args(argc, argv, options);
    if (parsed.has_value()) {
        return *parsed;
    }
    return run_sm(options);
}
