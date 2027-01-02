// nexigen_viewer_common — GUI-part tests that need no window (change
// viewer-common).
//
// ImGui keeps its style in the context and core ImGui needs no OpenGL or GLFW
// display, so the theme can be asserted here: this pins the palette so moving
// the file between viewers cannot change a colour silently.
#include <cstdio>
#include <string>

#include <imgui.h>

#include <nexigen/viewer/resource_guard.hpp>
#include <nexigen/viewer/splash_image.hpp>
#include <nexigen/viewer/theme.hpp>

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const char* expression, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL line %d: %s\n", line, expression);
    }
}

#define NX_CHECK(condition) check((condition), #condition, __LINE__)

bool near(float lhs, float rhs) {
    const float diff = lhs > rhs ? lhs - rhs : rhs - lhs;
    return diff < 0.0005F;
}

void check_color(ImGuiCol slot, float r, float g, float b, float a) {
    const ImVec4 color = ImGui::GetStyle().Colors[slot];
    const bool ok = near(color.x, r) && near(color.y, g) && near(color.z, b) && near(color.w, a);
    check(ok, "palette entry", __LINE__);
}

} // namespace

int main() {
    ImGui::CreateContext();
    nexigen::viewer::apply_dark_theme();

    const ImGuiStyle& style = ImGui::GetStyle();
    NX_CHECK(near(style.WindowRounding, 3.0F));
    NX_CHECK(near(style.FrameRounding, 3.0F));
    NX_CHECK(near(style.WindowBorderSize, 1.0F));
    NX_CHECK(near(style.ItemSpacing.x, 8.0F));
    NX_CHECK(near(style.ItemSpacing.y, 4.0F));
    NX_CHECK(near(style.CellPadding.x, 6.0F));
    NX_CHECK(near(style.CellPadding.y, 2.0F));
    NX_CHECK(near(style.ScrollbarSize, 14.0F));

    check_color(ImGuiCol_Text, 0.90F, 0.92F, 0.95F, 1.00F);
    check_color(ImGuiCol_TextDisabled, 0.48F, 0.50F, 0.55F, 1.00F);
    check_color(ImGuiCol_WindowBg, 0.075F, 0.082F, 0.095F, 1.00F);
    check_color(ImGuiCol_Border, 0.24F, 0.26F, 0.30F, 0.70F);
    check_color(ImGuiCol_CheckMark, 0.36F, 0.78F, 0.62F, 1.00F);
    check_color(ImGuiCol_SliderGrab, 0.36F, 0.78F, 0.62F, 1.00F);
    check_color(ImGuiCol_HeaderActive, 0.30F, 0.36F, 0.44F, 1.00F);
    check_color(ImGuiCol_TabSelected, 0.18F, 0.23F, 0.29F, 1.00F);
    check_color(ImGuiCol_TableRowBgAlt, 1.00F, 1.00F, 1.00F, 0.025F);
    check_color(ImGuiCol_NavCursor, 0.36F, 0.78F, 0.62F, 1.00F);

    // @scenario quality/viewer-common#Diagnostics render the guard and the splash image
    const nexigen::viewer::ResourceGuardConfig guard_config{};
    NX_CHECK(guard_config.to_string().find("cpu_limit=50") != std::string::npos);
    const nexigen::viewer::ResourceGuard guard{};
    NX_CHECK(guard.to_string().find("mode=normal") != std::string::npos);
    NX_CHECK(nexigen::viewer::to_string(guard) == guard.to_string());
    const nexigen::viewer::SplashImage empty{};
    NX_CHECK(empty.to_string().find("width=0") != std::string::npos);
    NX_CHECK(nexigen::viewer::to_string(empty) == empty.to_string());

    ImGui::DestroyContext();
    std::printf("viewer-common ui tests: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
