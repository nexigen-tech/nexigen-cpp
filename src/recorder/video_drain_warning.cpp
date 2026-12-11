// nexigen::recorder — compiled stderr sink for video-drain diagnostics.
//
// The header declares the hook; the daemon's one-line user-visible text stays
// identical while headers stop calling fprintf (spec app/compile-surface).
// This unit deliberately does not include the COM-facing video_drain header,
// so the COM-free recorder library can provide the symbol.
#include <cstdio>

namespace nexigen::recorder::detail {

void warn_video_drain(const char* text) noexcept {
    std::fprintf(stderr, "nexigen-recd: %s\n", text);
}

} // namespace nexigen::recorder::detail
