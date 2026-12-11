// Standalone-compile test for the serialization mandate header (change
// slim-result-header). This TU includes only serialization_mandate.hpp and
// exercises the generic formatter/free to_string it provides; it does not
// include result.hpp or any nlohmann header.
#include <cstdio>
#include <format>
#include <string>
#include <string_view>

#include <nexigen/core/serialization_mandate.hpp>

namespace {

struct MandateDemo {
    [[nodiscard]] std::string to_string() const { return "mandate-demo"; }
};

} // namespace

int main() {
    const MandateDemo value{};
    if (value.to_string() != "mandate-demo") {
        return 1;
    }
    if (std::format("{}", value) != "mandate-demo") {
        return 1;
    }
    if (nexigen::to_string(value) != "mandate-demo") {
        return 1;
    }
    std::printf("serialization mandate: standalone ok\n");
    return 0;
}
