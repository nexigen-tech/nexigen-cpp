// Render contract for the canmon decode mode (change canmon-decode, task 3.3):
// text is the channel plus the decoder's one-line rendering and the decoded
// signal names/values; JSON is the decoder's object plus a `channel` field.
#include <cstdint>
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/canopen/decode/co_decoded.hpp>

#include "../../tools/nexigen-canmon/decode_output.hpp"

namespace cod = nexigen::canopen::decode;
namespace canmon = nexigen::tools::canmon;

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

cod::CoSignal make_signal(const char* name, cod::EdsDataKind kind, std::int64_t signed_value,
                          const char* text) {
    cod::CoSignal signal{};
    signal.name = name;
    signal.kind = kind;
    signal.valid = true;
    signal.bits = 32U;
    signal.signed_value = signed_value;
    std::snprintf(signal.text.data(), signal.text.size(), "%s", text);
    return signal;
}

cod::CoDecoded make_decoded() {
    cod::CoDecoded decoded{};
    decoded.service = cod::CoService::Tpdo;
    decoded.status = cod::CoDecodeStatus::Ok;
    decoded.node_id = 5U;
    decoded.set_text("TPDO1 node 5 epoch 0");
    static_cast<void>(decoded.add_signal(
        make_signal("DrivePosition", cod::EdsDataKind::Unsigned, 305419896, "305419896")));
    static_cast<void>(
        decoded.add_signal(make_signal("DriveCurrent", cod::EdsDataKind::Integer, -2, "-2")));
    return decoded;
}

} // namespace

int main() {
    const cod::CoDecoded decoded = make_decoded();

    const std::string text = canmon::render(decoded, "can0", false);
    NX_CHECK(text == "[can0] CoDecoded(service=Tpdo, status=Ok, node=5, index=0x0000/0, "
                     "signals=2, text='TPDO1 node 5 epoch 0') signals: "
                     "DrivePosition=305419896, DriveCurrent=-2");
    NX_CHECK(text.find('\n') == std::string::npos);

    const std::string line = canmon::render(decoded, "can0", true);
    const nlohmann::json object = nlohmann::json::parse(line, nullptr, false);
    NX_CHECK(object.is_object());
    if (object.is_object()) {
        NX_CHECK(object.value("channel", std::string{}) == "can0");
        NX_CHECK(object.value("service", std::string{}) == "Tpdo");
        NX_CHECK(object.value("status", std::string{}) == "Ok");
        NX_CHECK(object.value("node_id", 0U) == 5U);
        NX_CHECK(object.value("text", std::string{}) == "TPDO1 node 5 epoch 0");
    }

    std::printf("canmon_decode_output: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
