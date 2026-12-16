// Parser contract for the canmon decode options (change canmon-decode, task
// 2.1): `--decode` and `--eds` exist only when the caller enables the
// capability, and the binding value is parsed structurally.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include <nexigen/tools/can/can_tool_options.hpp>

namespace can = nexigen::tools::can;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

can::CanToolOptions parse(const std::vector<const char*>& args, bool allow_decode) {
    auto parsed = can::parse_tool_options(static_cast<int>(args.size()), args.data(), allow_decode);
    NX_CHECK(parsed.has_value());
    return parsed.has_value() ? *parsed : can::CanToolOptions{};
}

std::vector<const char*> base_args() {
    return {"canmon-test", "--app-id", "X", "--channel", "can0=vcan0"};
}

} // namespace

int main() {
    {
        auto args = base_args();
        args.push_back("--decode");
        args.push_back("--eds");
        args.push_back("can0:5:/tmp/node5.eds");
        const auto options = parse(args, true);
        NX_CHECK(options.decode);
        NX_CHECK(options.eds.size() == 1U);
        if (!options.eds.empty()) {
            NX_CHECK(options.eds[0].channel == "can0");
            NX_CHECK(options.eds[0].node == 5U);
            NX_CHECK(options.eds[0].path == "/tmp/node5.eds");
            NX_CHECK(!options.eds[0].to_string().empty());
        }
    }
    {
        auto args = base_args();
        args.push_back("--eds");
        args.push_back("can0:5:a.eds");
        args.push_back("--eds");
        args.push_back("can1:7:b.eds");
        const auto options = parse(args, true);
        NX_CHECK(!options.decode);
        NX_CHECK(options.eds.size() == 2U);
    }
    {
        auto args = base_args();
        const auto options = parse(args, true);
        NX_CHECK(!options.decode);
        NX_CHECK(options.eds.empty());
    }
    {
        auto args = base_args();
        args.push_back("--decode");
        NX_CHECK(!can::parse_tool_options(static_cast<int>(args.size()), args.data(), false)
                      .has_value());
    }
    {
        auto args = base_args();
        args.push_back("--eds");
        args.push_back("can0:5:a.eds");
        NX_CHECK(!can::parse_tool_options(static_cast<int>(args.size()), args.data(), false)
                      .has_value());
    }
    for (const char* malformed : {"can0", "can0:5", ":5:a.eds", "can0::a.eds", "can0:x:a.eds"}) {
        auto args = base_args();
        args.push_back("--eds");
        args.push_back(malformed);
        NX_CHECK(
            !can::parse_tool_options(static_cast<int>(args.size()), args.data(), true).has_value());
    }
    {
        // Range validation is the monitor's startup job, not the parser's.
        auto args = base_args();
        args.push_back("--eds");
        args.push_back("can0:0:zero.eds");
        args.push_back("--eds");
        args.push_back("can0:200:big.eds");
        const auto options = parse(args, true);
        NX_CHECK(options.eds.size() == 2U);
        if (options.eds.size() == 2U) {
            NX_CHECK(options.eds[0].node == 0U);
            NX_CHECK(options.eds[1].node == 200U);
        }
    }

    std::printf("can_tool_options: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
