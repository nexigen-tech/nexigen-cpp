// Packaging smoke test (change json-out-of-line-core): the ErrorCode JSON pair
// is declared by the installed umbrella header and defined in the installed
// core archive. A consumer that serialises must link and resolve it from
// nexigen::core without any in-tree target.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/core/result.hpp>

int main() {
    using nexigen::core::ErrorCode;

    nlohmann::json encoded;
    to_json(encoded, ErrorCode::RateLimited);
    if (!encoded.is_string() || encoded.get<std::string>() != "RateLimited") {
        std::fputs("error-code to_json mismatch\n", stderr);
        return 1;
    }

    ErrorCode back = ErrorCode::Ok;
    from_json(encoded, back);
    if (back != ErrorCode::RateLimited) {
        std::fputs("error-code from_json mismatch\n", stderr);
        return 1;
    }

    // A non-string value leaves the target unchanged and never terminates.
    from_json(nlohmann::json(7), back);
    if (back != ErrorCode::RateLimited) {
        std::fputs("error-code hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed error-code JSON consumer: ok\n");
    return 0;
}
