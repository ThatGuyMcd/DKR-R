#pragma once
#include "library.hpp"
#include <miniz/miniz.h>
#include <stb/stb_image.h>
#include <stdexcept>
namespace dkr::store::laboratory {
// Every request uses a unique, empty directory. The store worker retires the
// exact file when review ends or its owner signs out.
struct ReviewZip {
    explicit ReviewZip(const std::filesystem::path& folder) : path(folder / "review.zip") {
        if (!std::filesystem::create_directories(folder))
            throw std::runtime_error("Could not reserve a private review folder.");
    }
    ReviewZip(const ReviewZip&) = delete;
    ReviewZip& operator=(const ReviewZip&) = delete;
    ~ReviewZip() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        std::filesystem::remove(path.parent_path(), ec);
    }
    const std::filesystem::path path;
};
// Reduce one image at a time on the store worker. No sibling lookup, disk extraction,
// renderer access or texture-pack activation is needed for a review contact sheet.
inline std::shared_ptr<const std::vector<Artwork>> preview_artwork(std::string_view source, const std::string& track,
                                                                   unsigned count) {
    auto check = [](bool ok) {
        if (!ok)
            throw std::runtime_error("Invalid private HD artwork.");
    };
    struct Zip {
        mz_zip_archive reader{};
        ~Zip() {
            mz_zip_reader_end(&reader);
        }
    };
    const auto extract = [&](Zip& zip, unsigned index, std::uint64_t limit) {
        mz_zip_archive_file_stat stat{};
        check(mz_zip_reader_file_stat(&zip.reader, index, &stat) && stat.m_uncomp_size && stat.m_uncomp_size <= limit);
        std::vector<unsigned char> data(stat.m_uncomp_size);
        check(mz_zip_reader_extract_to_mem(&zip.reader, index, data.data(), data.size(), 0));
        return data;
    };
    check(count > 0 && count <= 256 && source.size() <= upload_limit && identifier(track));
    Zip outer;
    check(mz_zip_reader_init_mem(&outer.reader, source.data(), source.size(), 0));
    const int index =
        mz_zip_reader_locate_file(&outer.reader, (track + "-hd.zip").c_str(), nullptr, MZ_ZIP_FLAG_CASE_SENSITIVE);
    check(index >= 0);
    auto payload = extract(outer, unsigned(index), upload_limit);
    Zip inner;
    check(mz_zip_reader_init_mem(&inner.reader, payload.data(), payload.size(), 0));
    check(mz_zip_reader_get_num_files(&inner.reader) == count + 1);
    auto pages = std::make_shared<std::vector<Artwork>>();
    pages->reserve(count);
    for (unsigned i = 0; i < count + 1; ++i) {
        mz_zip_archive_file_stat stat{};
        check(mz_zip_reader_file_stat(&inner.reader, i, &stat));
        const std::string name(stat.m_filename);
        if (name == "dkr-r-track.json")
            continue;
        constexpr std::string_view prefix = "Diddy Kong Racing#";
        check(name.starts_with(prefix) && name.ends_with("#0#2_all.png") && name.size() == prefix.size() + 20);
        auto image = extract(inner, i, 16 * 1024 * 1024);
        auto& page = pages->emplace_back();
        page.identity = name.substr(prefix.size(), 12);
        int channels;
        check(stbi_info_from_memory(image.data(), int(image.size()), &page.width, &page.height, &channels) &&
              page.width > 0 && page.height > 0 && page.width <= 16384 && page.height <= 16384 &&
              std::uint64_t(page.width) * page.height <= 16777216);
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load_from_memory(image.data(), int(image.size()), &page.width, &page.height, &channels, 4),
            stbi_image_free);
        check(bool(pixels));
        for (int y = 0; y < Artwork::side; ++y)
            for (int x = 0; x < Artwork::side; ++x) {
                int sx = (2 * x + 1) * page.width / (2 * Artwork::side);
                int sy = (2 * y + 1) * page.height / (2 * Artwork::side);
                std::copy_n(pixels.get() + 4 * (sy * page.width + sx), 4, page.pixels[y * Artwork::side + x].begin());
            }
    }
    check(pages->size() == count);
    return pages;
}
} // namespace dkr::store::laboratory
