// Out-of-tree consumer of the JSON-free vocabulary (change slim-result-header).
//
// This unit includes only error_code.hpp and is compiled without the nlohmann
// include directory, proving an installed consumer can use ErrorCode/Result
// without parsing JSON.
#include <cstdio>
#include <string_view>

#include <nexigen/core/error_code.hpp>

int main() {
    nexigen::core::Result<int> result = 7;
    if (!result.has_value() || *result != 7) {
        return 1;
    }
    nexigen::core::Status status{};
    if (!status.has_value()) {
        return 1;
    }
    const std::string_view name = nexigen::core::to_string(nexigen::core::ErrorCode::BufferFull);
    if (name != "BufferFull") {
        return 1;
    }
    std::printf("error-code consumer: %.*s\n", static_cast<int>(name.size()), name.data());
    return 0;
}
