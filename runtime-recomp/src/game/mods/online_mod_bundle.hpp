#pragma once
#include "online_mod_manifest.hpp"
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <stop_token>

namespace dkr::mods::online {
// A null entry is a verified disk-backed payload, never an empty transfer.
using PayloadSink = std::function<void(const Payload&, const Bytes&)>;
struct Bundle {
    Manifest manifest;
    std::map<std::string, std::shared_ptr<const Bytes>> payloads;
    std::function<std::shared_ptr<const Bytes>(const Payload&)> reload;
    void spill_last(const PayloadSink& sink) {
        if (sink) {
            const auto& item = manifest.payloads.back();
            auto& bytes = payloads.at(item.digest);
            sink(item, *bytes);
            bytes.reset();
        }
    }
};
Bundle export_legacy(const std::filesystem::path& library, std::string revision, std::stop_token stop = {},
                     const PayloadSink& sink = {});
Bytes pack_track_lab(const std::filesystem::path& directory, std::stop_token stop = {});
void unpack_track_lab(View bytes, const std::filesystem::path& fresh_directory, std::stop_token stop = {});
// Reject links/reparse points on every existing path component.
void check_storage(const std::filesystem::path& path, bool directory);
} // namespace dkr::mods::online
