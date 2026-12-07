// libFuzzer harness for the bare .nxrec/.nxvid segment reader.
// Built only with -DNEXIGEN_BUILD_FUZZERS=ON (Clang).
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <unistd.h>
#include <vector>

#include <nexigen/recorder/session_reader.hpp>
#include <nexigen/recorder/wire_types.hpp>

namespace recorder = nexigen::recorder;

namespace {

bool visit_record(void*, const recorder::RecordHeader&, std::span<const std::byte>,
                  std::uint64_t) noexcept {
    return true;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size == 0U) {
        return 0;
    }
    char path[] = "/tmp/nexigen-fuzz-XXXXXX.nxrec";
    const int fd = ::mkstemps(path, 6);
    if (fd < 0) {
        return 0;
    }
    const ssize_t written = ::write(fd, data, size);
    ::close(fd);
    if (written != static_cast<ssize_t>(size)) {
        ::unlink(path);
        return 0;
    }

    auto reader = recorder::SessionReader::open_segment(path);
    if (reader.has_value()) {
        static_cast<void>(reader->datasets());
        static_cast<void>(reader->for_each(0U, false, 0U, 0U, false, &visit_record, nullptr));

        recorder::VideoFrameRef reference{};
        reference.vid_segment_seq = 0U;
        reference.vid_offset = 0U;
        reference.vid_size = static_cast<std::uint32_t>(size < 4096U ? size : 4096U);
        if (size >= sizeof(reference.vid_crc32c)) {
            std::memcpy(&reference.vid_crc32c, data, sizeof(reference.vid_crc32c));
        }
        static_cast<void>(reader->read_video(reference));
    }

    ::unlink(path);
    std::string index_path(path);
    index_path += ".nxidx";
    ::unlink(index_path.c_str());
    return 0;
}
