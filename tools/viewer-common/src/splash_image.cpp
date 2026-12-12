#include <nexigen/viewer/splash_image.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <string>
#include <vector>

#include <GL/gl.h>
#include <imgui.h>
#include <png.h>

#include "nexigen_splash_asset.hpp"

namespace nexigen::viewer {

SplashImage::~SplashImage() {
    release();
}

SplashImage::SplashImage(SplashImage&& other) noexcept
    : texture_(other.texture_), width_(other.width_), height_(other.height_) {
    other.texture_ = 0;
    other.width_ = 0;
    other.height_ = 0;
}

SplashImage& SplashImage::operator=(SplashImage&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    release();
    texture_ = other.texture_;
    width_ = other.width_;
    height_ = other.height_;
    other.texture_ = 0;
    other.width_ = 0;
    other.height_ = 0;
    return *this;
}

void SplashImage::release() noexcept {
    if (texture_ != 0U) {
        glDeleteTextures(1, &texture_);
        texture_ = 0U;
    }
}

nexigen::core::Result<SplashImage> SplashImage::load_embedded() noexcept {
    png_image png{};
    png.version = PNG_IMAGE_VERSION;
    if (png_image_begin_read_from_memory(&png, assets::kNexigenSplashPng.data(),
                                         assets::kNexigenSplashPng.size()) == 0) {
        return std::unexpected(nexigen::core::ErrorCode::CorruptData);
    }
    png.format = PNG_FORMAT_RGB;
    std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(png));
    if (png_image_finish_read(&png, nullptr, pixels.data(), 0, nullptr) == 0) {
        png_image_free(&png);
        return std::unexpected(nexigen::core::ErrorCode::CorruptData);
    }
    png_image_free(&png);

    SplashImage image{};
    image.width_ = static_cast<int>(png.width);
    image.height_ = static_cast<int>(png.height);
    GLuint texture = 0;
    glGenTextures(1, &texture);
    if (texture == 0U) {
        return std::unexpected(nexigen::core::ErrorCode::SystemError);
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    while (glGetError() != GL_NO_ERROR) {}
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, image.width_, image.height_, 0, GL_RGB, GL_UNSIGNED_BYTE,
                 pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    if (glGetError() != GL_NO_ERROR) {
        glDeleteTextures(1, &texture);
        return std::unexpected(nexigen::core::ErrorCode::SystemError);
    }
    image.texture_ = texture;
    return image;
}

std::string SplashImage::to_string() const {
    return std::format("SplashImage(width={}, height={}, texture={})", width_, height_, texture_);
}

std::string to_string(const SplashImage& image) {
    return image.to_string();
}

namespace {

/// @brief Backdrop behind the splash artwork.
///
/// This is the former `canview` stage colour. `logview` used its window
/// background `(0.06, 0.07, 0.08)`; the union keeps the darker stage, and no
/// test asserts pixels (ADR 0027, design D3).
constexpr ImU32 kSplashStageColor = IM_COL32(8, 10, 12, 255);

} // namespace

void draw_splash(const SplashImage& image, float alpha) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    const float width = static_cast<float>(image.width());
    const float height = static_cast<float>(image.height());
    if (width <= 0.0F || height <= 0.0F) {
        return;
    }
    const float scale = std::min(viewport->Size.x / width, viewport->Size.y / height);
    const ImVec2 size{width * scale, height * scale};
    const ImVec2 position{(viewport->Size.x - size.x) * 0.5F, (viewport->Size.y - size.y) * 0.5F};
    draw->AddRectFilled(ImVec2(0.0F, 0.0F), viewport->Size, kSplashStageColor);
    const float opacity = std::clamp(alpha, 0.0F, 1.0F);
    draw->AddImage(static_cast<ImTextureID>(image.texture()), position,
                   ImVec2(position.x + size.x, position.y + size.y), ImVec2(0.0F, 0.0F),
                   ImVec2(1.0F, 1.0F), IM_COL32(255, 255, 255, static_cast<int>(opacity * 255.0F)));
}

} // namespace nexigen::viewer
