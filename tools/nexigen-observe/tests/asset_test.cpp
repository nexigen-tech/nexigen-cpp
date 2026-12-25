// nexigen-observe — embedded asset synchronization and security checks.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include <nexigen/observe/assets.hpp>

namespace observe = nexigen::observe;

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
} // namespace

int main(int argc, char** argv) {
    // @scenario tools/nexigen-observe#Static UI assets are embedded
    const std::filesystem::path source =
        argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::current_path();
    const std::filesystem::path ui = source / "tools/nexigen-observe/ui";
    NX_CHECK(std::filesystem::is_directory(ui));
    NX_CHECK(std::string_view(observe::embedded_uplot_version()) == "1.6.32");
    std::size_t disk_files = 0U;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(ui)) {
        if (entry.is_regular_file()) {
            ++disk_files;
        }
    }
    std::size_t asset_count = 0U;
    const observe::EmbeddedAsset* const begin = observe::embedded_assets_begin();
    const observe::EmbeddedAsset* const end = observe::embedded_assets_end();
    for (const observe::EmbeddedAsset* asset = begin; asset != end; ++asset) {
        ++asset_count;
        const std::filesystem::path path = ui / asset->path;
        NX_CHECK(std::filesystem::is_regular_file(path));
        std::ifstream file(path, std::ios::in | std::ios::binary);
        std::string content((std::istreambuf_iterator<char>(file)),
                            std::istreambuf_iterator<char>());
        NX_CHECK(content.size() == asset->size);
        NX_CHECK(asset->size == 0U || std::memcmp(content.data(), asset->data, asset->size) == 0);
        NX_CHECK(asset->content_type != nullptr && asset->content_type[0] != '\0');
        NX_CHECK(asset->sha256 != nullptr && std::strlen(asset->sha256) == 64U);
        const std::string_view text = content;
        const bool vendor_js =
            std::string_view(asset->path).find("vendor/uplot/uPlot.iife") != std::string_view::npos;
        if (!vendor_js) {
            NX_CHECK(text.find("http://") == std::string_view::npos);
            NX_CHECK(text.find("https://") == std::string_view::npos);
        }
        NX_CHECK(observe::find_embedded_asset(asset->path) == asset);
        NX_CHECK(observe::find_embedded_asset(std::string("/") + asset->path) == asset);
    }
    NX_CHECK(asset_count == disk_files);
    const observe::EmbeddedAsset* index = observe::find_embedded_asset("index.html");
    NX_CHECK(index != nullptr);
    if (index != nullptr) {
        const std::string_view html(reinterpret_cast<const char*>(index->data), index->size);
        NX_CHECK(html.find("<script>") == std::string_view::npos);
        NX_CHECK(html.find("style=") == std::string_view::npos);
        NX_CHECK(html.find("/theme-init.js") != std::string_view::npos);
    }
    const observe::EmbeddedAsset* license = observe::find_embedded_asset("vendor/uplot/LICENSE");
    NX_CHECK(license != nullptr);
    if (license != nullptr) {
        const std::string_view text(reinterpret_cast<const char*>(license->data), license->size);
        NX_CHECK(text.find("MIT License") != std::string_view::npos);
    }
    NX_CHECK(observe::find_embedded_asset("missing") == nullptr);
    if (g_failures != 0) {
        std::fprintf(stderr, "observe_asset_tests: %d/%d checks failed\n", g_failures, g_checks);
        return 1;
    }
    std::printf("observe_asset_tests: %d checks passed\n", g_checks);
    return 0;
}
