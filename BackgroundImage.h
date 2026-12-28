#pragma once
#include "Texture.h"
#include <filesystem>
#include <memory>

struct BackgroundImage {
    std::filesystem::path path;
    std::unique_ptr<Texture2D> texture;
    int width{}, height{};
    static bool supports(const std::filesystem::path& file);
    void open(const std::filesystem::path& file);
};
