// libFuzzer harness for MCAP chunk decoding.
// Built only with -DNEXIGEN_BUILD_FUZZERS=ON and -DNEXIGEN_ENABLE_MCAP=ON.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <unistd.h>

#include <mcap/mcap.hpp>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size == 0U) {
        return 0;
    }
    char path[] = "/tmp/nexigen-mcap-XXXXXX.mcap";
    const int fd = ::mkstemps(path, 5);
    if (fd < 0) {
        return 0;
    }
    const ssize_t written = ::write(fd, data, size);
    ::close(fd);
    if (written != static_cast<ssize_t>(size)) {
        ::unlink(path);
        return 0;
    }

    mcap::McapReader reader;
    const mcap::Status opened = reader.open(std::string_view(path, std::strlen(path)));
    if (opened.ok()) {
        static_cast<void>(reader.readSummary(mcap::ReadSummaryMethod::NoFallbackScan));
        for (const auto& message : reader.readMessages()) {
            static_cast<void>(message);
        }
    }
    reader.close();
    ::unlink(path);
    return 0;
}
