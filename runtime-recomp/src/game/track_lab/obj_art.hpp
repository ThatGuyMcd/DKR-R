#pragma once
#include "obj_scene.hpp"
#include "stb/stb_image.h"
#include "stb/stb_image_write.h"
#include <memory>

namespace dkr::track_lab::obj_scene {
struct Image {
    int w{}, h{};
    std::unique_ptr<unsigned char, decltype(&stbi_image_free)> rgba{nullptr, stbi_image_free};

    void load(Source& source, const std::string& file) {
        if (file.empty())
            return;
        const auto ext = lower(name(fs::u8path(file).extension()));
        check(ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".tga" || ext == ".bmp",
              "Use PNG, JPG, BMP or TGA: " + file);
        auto data = source.read(file, 32 * mb);
        int channels = 0;
        check(stbi_info_from_memory(data.data(), int(data.size()), &w, &h, &channels) && w > 0 && h > 0 && w <= 4096 &&
                  h <= 4096,
              "Unreadable or larger than 4096 pixels: " + file);
        rgba.reset(stbi_load_from_memory(data.data(), int(data.size()), &w, &h, &channels, 4));
        check(bool(rgba), "Cannot decode " + file);
    }
    int channel(int x, int y, int width, int height, int c) const {
        if (!rgba)
            return 255;
        return rgba.get()[4 * ((y * h / height) * w + x * w / width) + c];
    }
};
struct Painter {
    size_t pixelsLeft{80 * mb}, bytesLeft{64 * mb};

    void operator()(Source& source, const Material& m, Tile& tile, Bytes& png) {
        Image color, mask;
        color.load(source, m.diffuse);
        mask.load(source, m.opacity);
        const int width = std::max({32, color.w, mask.w}), height = std::max({32, color.h, mask.h});
        check(size_t(width * height) <= pixelsLeft, "Too many image pixels. Resize the scene textures.");
        pixelsLeft -= width * height;
        Bytes pixels(size_t(width) * height * 4);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                for (int c = 0; c < 4; ++c) {
                    const auto alpha = c == 3 ? mask.channel(x, y, width, height, 0) / 255.f : 1.f;
                    pixels[4 * (y * width + x) + c] = static_cast<unsigned char>(
                        std::lround(color.channel(x, y, width, height, c) * m.tint[c] * alpha));
                }
        // Average each game texel in premultiplied colour to avoid dark fringes on cutouts.
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                unsigned sum[4]{}, samples = 0;
                for (int j = y * height / 32; j < (y + 1) * height / 32; ++j)
                    for (int i = x * width / 32; i < (x + 1) * width / 32; ++i) {
                        const auto* px = pixels.data() + 4 * (j * width + i);
                        for (int c = 0; c < 3; ++c)
                            sum[c] += px[c] * px[3];
                        sum[3] += px[3];
                        ++samples;
                    }
                uint32_t packed = ((sum[3] + samples / 2) / samples) << 24;
                for (int c = 0; c < 3; ++c)
                    packed |= ((sum[c] + sum[3] / 2) / std::max(1u, sum[3])) << (8 * c);
                tile.pixels[y * 32 + x] = packed;
            }
        if (!color.rgba && !mask.rgba)
            return;
        auto write = [](void* dst, void* data, int count) {
            auto& bytes = *static_cast<Bytes*>(dst);
            auto* p = static_cast<unsigned char*>(data);
            bytes.insert(bytes.end(), p, p + count);
        };
        check(stbi_write_png_to_func(write, &png, width, height, 4, pixels.data(), width * 4) && !png.empty() &&
                  png.size() <= 16 * mb && png.size() <= bytesLeft,
              "HD artwork exceeds the export limit (16 MiB per texture, 64 MiB total). Resize source artwork.");
        bytesLeft -= png.size();
    }
};
inline void store_art(Scene& scene, const fs::path& home) {
    if (!scene.images)
        return;
    auto folder = home / (scene.project.id + "-art");
    fs::create_directories(home);
    check(fs::create_directory(folder), "Artwork folder already exists. Import again into a new project.");
    try {
        for (size_t i = 0; i < scene.png.size(); ++i) {
            const auto& bytes = scene.png[i];
            if (bytes.empty())
                continue;
            auto path = folder / ("material-" + std::to_string(i + 1) + ".png");
            std::ofstream out(path, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            out.close();
            check(bool(out), "Could not save the project's HD artwork.");
            scene.project.tiles[i].hdPath = name(path);
        }
    } catch (...) {
        std::error_code ec;
        for (size_t i = 0; i < scene.png.size(); ++i)
            fs::remove(folder / ("material-" + std::to_string(i + 1) + ".png"), ec);
        fs::remove(folder, ec);
        throw;
    }
}
} // namespace dkr::track_lab::obj_scene
