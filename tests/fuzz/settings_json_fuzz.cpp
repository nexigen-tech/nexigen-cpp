// libFuzzer harness for the chrono settings JSON loader.
// Built only with -DNEXIGEN_BUILD_FUZZERS=ON (Clang).
#include <cstddef>
#include "../support/chrono_config_drafts.hpp"
#include <cstdint>
#include <unistd.h>

#include <nexigen/chrono/settings.hpp>
#include <nexigen/core/settings_paths.hpp>

namespace chrono = nexigen::chrono;
namespace core = nexigen::core;

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size == 0U) {
        return 0;
    }
    char path[] = "/tmp/nexigen-settings-XXXXXX.json";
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

    chrono::Settings settings;
    static_cast<void>(chrono::load_chrono_settings(core::SettingsPath{path}, settings));
    chrono::ChronoProviderDraft config{};
    static_cast<void>(chrono::apply_to(settings, config));
    ::unlink(path);
    return 0;
}
