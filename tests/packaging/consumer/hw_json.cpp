// Packaging smoke test (change json-out-of-line-wave-3, moved to wire by
// extract-wire-module): the CAN vocabulary JSON pair is declared by the
// installed header and defined in the installed wire archive.
#include <cstdio>
#include <string>

#include <nlohmann/json.hpp>

#include <nexigen/wire/can/can_channel_state.hpp>

int main() {
    using nexigen::wire::can::CanChannelState;

    nlohmann::json encoded;
    to_json(encoded, CanChannelState::BusOff);
    if (!encoded.is_string() || encoded.get<std::string>() != "BusOff") {
        std::fputs("hw to_json mismatch\n", stderr);
        return 1;
    }

    CanChannelState back = CanChannelState::Unknown;
    from_json(encoded, back);
    if (back != CanChannelState::BusOff) {
        std::fputs("hw from_json mismatch\n", stderr);
        return 1;
    }

    from_json(nlohmann::json(7), back);
    if (back != CanChannelState::BusOff) {
        std::fputs("hw hostile input changed the target\n", stderr);
        return 1;
    }

    std::printf("installed hw JSON consumer: ok\n");
    return 0;
}
