#include "catalogue.hpp"
#include "../rice_texture_pack_policy.hpp"
#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <limits>
#include <tuple>
#include <stb/stb_image.h>
#include <miniz/miniz.h>
#include <memory>

namespace dkr::visual {
namespace {
using namespace mods;
using code::Json;
namespace fs = std::filesystem;
void require(bool condition, const char* message) {
    if (!condition)
        throw Error(message);
}
unsigned number(const Json& n, unsigned max) {
    require(n.is_number_unsigned() && n.get<std::uint64_t>() <= max, "invalid asset count");
    return n.get<unsigned>();
}
int bounded(const Json& n, int min, int max) {
    require(n.is_number_integer() && n.get<double>() >= min && n.get<double>() <= max, "invalid asset integer");
    return n.get<int>();
}
std::uint32_t read32(View v, std::size_t offset) {
    require(offset <= v.size() && v.size() - offset >= 4, "truncated data");
    return unsigned(v[offset]) | (unsigned(v[offset + 1]) << 8) | (unsigned(v[offset + 2]) << 16) |
           (unsigned(v[offset + 3]) << 24);
}
std::uint64_t texture_key(const std::string& digest) {
    std::uint64_t h = 0;
    require(digest.size() == 64 && std::from_chars(digest.data(), digest.data() + 16, h, 16).ec == std::errc{} && h,
            "invalid texture key");
    return h;
}
Rule binding(const Json& row, const AssetBank& bank) {
    Rule r;
    r.source = row.at("source").get<std::string>();
    const auto kind = row.at("kind").get<std::string>();
    r.sprite = kind == "sprite";
    require(r.sprite || kind == "model", "unknown target");
    require(r.source.starts_with(r.sprite ? "ASSET_SPRITE_" : "ASSET_OBJECTMODEL_") && r.source.size() <= 160,
            "invalid asset name");
    const auto& b = row.at("bindings").at(bank.revision() == "us.v77" ? "77" : "80");
    r.index = number(b.at(0), 65535);
    require(sha256(bank.record(r.sprite ? 12 : 29, r.index)) == b.at(1).get<std::string>(),
            "source record differs from pack binding");
    if (row.contains("course"))
        r.course = bounded(row.at("course"), -1, 255);
    if (row.contains("slot"))
        r.slot = bounded(row.at("slot"), -1, 127);
    if (row.contains("position") && !row.at("position").empty()) {
        const auto& pos = row.at("position");
        require(pos.is_array() && pos.size() == 3 && r.course >= 0 && r.sprite, "bad sprite placement");
        r.position = std::array<int, 3>{bounded(pos[0], -32768, 32767), bounded(pos[1], -32768, 32767),
                                        bounded(pos[2], -32768, 32767)};
    }
    return r;
}
// The sprite atlas rotates the coin and waves the flag. Use the original
// front tile once, since the new geometry supplies that movement itself.
// No sprite pixels are stored in the mod. Resolve through the same local
// asset bank used to match the profile to this revision.
Bytes stock_emblem(const AssetBank& bank, const Rule& rule, std::uint64_t& alias) {
    auto sprite = bank.record(12, rule.index);
    require(sprite.size() >= 14 && sprite[12] == 0 && sprite[13] == 1, "unexpected emblem layout");
    auto tile = bank.record(4, be16(sprite, 0));
    require(tile.size() >= 32, "short emblem texture");
    Bytes inflated;
    if (tile[29]) {
        inflated = inflate_asset(tile.subspan(32), 512 * 1024);
        tile = inflated;
    }
    constexpr unsigned width = 40, height = 37;
    require(tile.size() >= 32 + width * height * 2 && tile[0] == width && tile[1] == height && (tile[2] & 15) == 1,
            "unexpected emblem format");
    // Match the Rice importer's 16-bit RGBA identity using unmodified
    // interlaced source words, before expanding or rearranging the pixels.
    std::uint32_t crc = 0;
    for (unsigned y = 0; y < height; ++y) {
        std::uint32_t value = 0;
        for (int x = int(width * 2) - 4; x >= 0; x -= 4) {
            const auto offset = 32 + y * width * 2 + unsigned(x);
            value = ((std::uint32_t(be16(tile, offset)) << 16) | be16(tile, offset + 2)) ^ unsigned(x);
            crc = std::rotl(crc, 4) + value;
        }
        crc += value ^ (height - 1 - y);
    }
    char identity[16];
    std::snprintf(identity, sizeof(identity), "%08x#0#2", crc);
    alias = runtime::rice_texture::native_alias(identity);
    const bool interlaced = (be16(tile, 6) & 0x400) != 0;
    std::array<std::uint8_t, width * height * 4> pixels{};
    for (unsigned i = 0; i < width * height; ++i) {
        const auto offset = i * 2 ^ (interlaced && ((i / width) & 1) ? 4U : 0U);
        const auto texel = be16(tile, 32 + offset);
        for (unsigned n = 0; n < 3; ++n) {
            const unsigned channel = (texel >> (11 - n * 5)) & 31U;
            pixels[4 * i + n] = std::uint8_t((channel << 3) | (channel >> 2));
        }
        pixels[4 * i + 3] = texel & 1 ? 255 : 0;
    }
    std::size_t length = 0;
    std::unique_ptr<void, decltype(&mz_free)> png(
        tdefl_write_image_to_png_file_in_memory(pixels.data(), width, height, 4, &length), &mz_free);
    require(png && length, "emblem upload");
    const auto* start = static_cast<const std::uint8_t*>(png.get());
    return Bytes(start, start + length);
}
Rect tile_rect(View texture, int ax, int ay) {
    require(texture.size() >= 32 && texture[0] >= 2 && texture[1] >= 2, "invalid tile");
    int w = texture[0], h = texture[1];
    Rect r{float(int(std::int8_t(texture[3])) - ax),
           float(ay - int(std::int8_t(texture[4])) - 1),
           float(w - 1),
           float(h - 1),
           {}};
    Bytes decoded;
    if (texture[29]) {
        decoded = inflate_asset(texture.subspan(32), 512 * 1024);
        texture = decoded;
    }
    require(texture.size() >= 32, "short decoded sprite");
    const auto format = texture[2] & 15;
    const unsigned stride = format == 0 ? 4 : format == 5 ? 1 : 2;
    if ((format == 0 || format == 1 || format == 5) && texture.size() >= 32 + std::size_t(w * h * stride)) {
        const bool interlaced = (be16(texture, 6) & 0x400) != 0;
        for (int y = 0; y < h; ++y) {
            int left = w - 1, right = 0, start = -1;
            for (int x = 0; x < w; ++x) {
                unsigned at = unsigned(y * w + x) * stride;
                if (interlaced && (y & 1))
                    at ^= format == 0 ? 8U : 4U;
                if (32 + at + stride <= texture.size() && opaque_texel(texture[31 + at + stride], format)) {
                    left = std::min(left, x);
                    right = std::max(right, x);
                    if (start < 0)
                        start = x;
                } else if (start >= 0) {
                    r.runs.push_back({y, start, x - 1});
                    start = -1;
                }
            }
            if (start >= 0)
                r.runs.push_back({y, start, w - 1});
            if (left > right)
                left = right = w / 2;
            r.silhouette.push_back({float(left) / r.w, float(right) / r.w});
        }
    }
    return r;
}
using Authored = std::map<Catalogue::Key, Rule>;
Authored profiles(Catalogue& result, const AssetBank& bank, const code::Package& p, const Json& config,
                  unsigned priority) {
    Authored authored;
    Options o;
    const auto opt = [&](const char* name, int lo, int hi, int def) {
        return std::clamp(config.value(name, double(def)), double(lo), double(hi));
    };
    o.vegetation = opt("vegetation", 0, 1, 1) > 0;
    o.detailed_parts = opt("detailed_parts", 0, 1, 0) > 0;
    o.wheels = opt("wheels", 0, 1, 1) > 0;
    const auto custom = (unsigned(opt("tyre_red", 0, 255, 200)) << 16) |
                        (unsigned(opt("tyre_green", 0, 255, 43)) << 8) | unsigned(opt("tyre_blue", 0, 255, 54));
    o.tyre_rgb = tyre_colour(unsigned(opt("wheel_colour", 0, int(tyre_palette.size()), 0)), custom);
    o.quality = unsigned(opt("quality", 0, 2, 1));
    o.diagnostics = opt("diagnostics", 0, 1, 0) > 0;
    o.depth = float(opt("depth", 25, 150, 100) * .01);
    o.width = float(opt("width", 60, 160, 100) * .01);
    o.density = float(opt("density", 50, 150, 100) * .01);
    o.distance = float(opt("distance", 25, 200, 100) * .01);
    result.diagnostics |= o.diagnostics;
    const auto doc = code::parse_document(p.resources.at("visual_rules"), 128 * 1024);
    const auto& rows = doc.at("profiles");
    require(doc.at("schema") == 1 && rows.is_array() && rows.size() <= 128, "profile limit");
    const std::map<std::string, Shape> shapes{
        {"conifer", Shape::Conifer}, {"crown", Shape::Crown},         {"bush", Shape::Bush},
        {"flower", Shape::Flower},   {"fronds", Shape::Fronds},       {"blades", Shape::Blades},
        {"wheel", Shape::Wheel},     {"prop", Shape::Prop},           {"relief", Shape::Relief},
        {"fan", Shape::Fan},         {"propeller", Shape::Propeller}, {"balloon", Shape::Balloon}};
    for (const auto& row : rows) {
        try {
            auto r = binding(row, bank);
            if (row.at("shape") == "mesh") {
                // A selector for packaged geometry only. Never install an
                // empty fallback if the pack fails validation or is absent.
                require(r.slot == -1 && r.course == -1 && !r.position, "mesh profile must target a whole object");
                const auto option = row.at("category").get<std::string>();
                require(option == "weapons" || option == "hazards" || option == "props" || option == "vegetation" ||
                            option == "relief",
                        "unknown mesh category");
                if (opt(option.c_str(), 0, 1, 1) > 0) {
                    r.settings = o;
                    r.vegetation = option == "vegetation";
                    authored.emplace(Catalogue::Key{r.sprite, r.index}, std::move(r));
                }
                continue;
            }
            require(r.sprite && r.slot == -1, "a generator needs a whole sprite");
            r.priority = priority;
            r.owner = p.id;
            r.settings = o;
            r.shape = shapes.at(row.at("shape").get<std::string>());
            const bool wheel = r.shape == Shape::Wheel;
            const bool rotating = rotor(r.shape);
            const bool balloon = r.shape == Shape::Balloon;
            if (rotating)
                (void)bounded(row.at("phase"), 0, 1); // Legacy sprite selector, never a rotation angle.
            if (wheel)
                r.phase = unsigned(bounded(row.value("phase", 0), 0, 3));
            const bool prop = r.shape == Shape::Prop || r.shape == Shape::Relief;
            if (!(rotating  ? opt("rotors", 0, 1, 1) > 0
                  : balloon ? opt("props", 0, 1, 1) > 0
                  : wheel   ? o.wheels
                  : prop    ? opt(r.shape == Shape::Prop ? "props" : "relief", 0, 1, 1) > 0
                            : o.vegetation))
                continue;
            auto bytes = bank.record(12, r.index);
            require(bytes.size() >= 14, "short sprite header");
            unsigned frames = be16(bytes, 2);
            require(frames >= 1 && frames <= 32 && bytes.size() > 12 + frames && bytes[12] == 0 &&
                        (prop || frames == (wheel || rotating ? 16U : 1U)),
                    "unsupported sprite layout");
            for (unsigned j = 0; j < frames; ++j)
                require(bytes[13 + j] > bytes[12 + j], "empty frame");
            const auto count = bytes[12 + (wheel || rotating ? 1 : frames)];
            require(count <= 32, "tile budget");
            r.lods.resize(2);
            std::vector<Rect> tiles;
            for (unsigned i = 0; i < count; ++i) {
                auto rect = tile_rect(bank.record(4, be16(bytes, 0) + i), std::int16_t(be16(bytes, 4)),
                                      std::int16_t(be16(bytes, 6)));
                require(rect.runs.size() <= 2048, "tile too fragmented");
                tiles.push_back(std::move(rect));
            }
            if (rotating) {
                require(bytes[12 + frames] == frames, "rotor needs one tile per view");
                // Both phases use the same physical size. Their directional
                // images have different crops and must not resize the rotor.
                const float radius = r.shape == Shape::Fan ? 13.F : 15.F;
                for (unsigned lod = 0; lod < 2; ++lod)
                    r.lods[lod] = make_rotor(r.shape, lod, o, radius);
            } else if (balloon) {
                require(tiles.size() == 3 && !tiles[0].silhouette.empty() && !tiles[1].silhouette.empty(),
                        "expected three balloon tiles with colour and alpha");
                for (unsigned lod = 0; lod < 2; ++lod)
                    for (unsigned part = 0; part < tiles.size(); ++part)
                        r.lods[lod].push_back(make_balloon(tiles, part, lod));
            } else {
                for (const auto& rect : tiles) {
                    for (unsigned lod = 0; lod < 2; ++lod)
                        r.lods[lod].push_back(foliage(r.shape) ? canopy(rect, tiles, r.shape, o, lod)
                                                               : revolve(rect, r.shape, o, lod));
                }
            }
            result.add(std::move(r));
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[visual-assets] skipped profile in %s (%s)\n", p.id.c_str(), e.what());
        }
    }
    return authored;
}
// File creation can race a second game process. A create failure alone
// never makes the existing file trustworthy. Compare it with the pack.
struct CacheUnavailable {};
bool cache_file(const fs::path& path, View bytes) {
    const auto file = private_storage_path(path);
    auto matches = [&] {
        require(!fs::is_symlink(file) && fs::is_regular_file(file), "invalid visual cache entry");
        if (fs::file_size(file) != bytes.size())
            return false;
        try {
            return sha256(read_file(path, bytes.size())) == sha256(bytes);
        } catch (const Error&) {
            throw CacheUnavailable{};
        }
    };
    require(!fs::is_symlink(file), "invalid visual cache entry");
    if (fs::exists(file))
        return matches();
    try {
        write_new_file(path, bytes);
    } catch (const Error&) {
        if (fs::exists(file) && matches())
            return true;
        throw CacheUnavailable{};
    }
    return matches();
}
} // namespace
void Catalogue::add(Rule r) {
    std::size_t cost = sizeof(Rule);
    for (const auto& lod : r.lods)
        for (const auto& m : lod)
            cost += m.vertices.size() * sizeof(Vertex) + m.indices.size() * 4;
    require(cost <= 256 * mods::MiB - bytes, "visual memory budget");
    auto& group = rules[{r.sprite, r.index}];
    for (const auto& prior : group)
        require(std::tie(prior.priority, prior.slot, prior.course, prior.position) !=
                    std::tie(r.priority, r.slot, r.course, r.position),
                "conflicting rules");
    bytes += cost;
    group.push_back(std::move(r));
}
void Catalogue::sort() {
    for (auto& entry : rules)
        std::stable_sort(entry.second.begin(), entry.second.end(), [](const Rule& a, const Rule& b) {
            if (a.priority != b.priority)
                return a.priority < b.priority;
            if (a.specificity() != b.specificity())
                return a.specificity() > b.specificity();
            return a.slot < b.slot;
        });
}
void Catalogue::bind_character_parts(const AssetBank::Overrides& additions,
                                     const std::function<View(unsigned, unsigned)>& record) {
    character_parts.clear();
    // allocate_characters relocates the first texture index of each sprite.
    // Compare the rest of the descriptor and every directional image. An
    // authored skin, a different crop or an ambiguous phase stays native.
    std::vector<unsigned> parts;
    for (const auto& [key, group] : rules)
        if (key.first && std::any_of(group.begin(), group.end(), [](const Rule& r) {
                return (r.shape == Shape::Wheel || rotor(r.shape)) &&
                       r.source.starts_with("ASSET_SPRITE_VEHICLE_PARTS_");
            }))
            parts.push_back(key.second);
    for (const auto& [key, bytes] : additions) {
        if (key.first != 12 || rules.contains({true, key.second}) || bytes.size() < 29 || be16(bytes, 2) != 16 ||
            bytes[12] != 0 || bytes[28] != 16)
            continue;
        std::optional<unsigned> match;
        for (auto id : parts) {
            const auto source = record(12, id);
            if (source.size() != bytes.size() || !std::ranges::equal(source.subspan(2), View(bytes).subspan(2)))
                continue;
            bool identical = true;
            for (unsigned tile = 0; tile < 16; ++tile) {
                const auto copy = additions.find({4, be16(bytes, 0) + tile});
                if (copy == additions.end() || copy->second.empty() ||
                    !std::ranges::equal(copy->second, record(4, be16(source, 0) + tile))) {
                    identical = false;
                    break;
                }
            }
            if (!identical)
                continue;
            if (match) {
                match.reset();
                break;
            }
            match = id;
        }
        if (match)
            character_parts.emplace(key.second, *match);
    }
}
const Rule* Catalogue::find(bool sprite, unsigned index, int level, const std::array<int, 3>& xyz, int slot) const {
    const auto alias = sprite ? character_parts.find(index) : character_parts.end();
    if (alias != character_parts.end())
        index = alias->second;
    auto it = rules.find({sprite, index});
    if (it != rules.end())
        for (const auto& r : it->second)
            if (r.matches(level, xyz)) {
                // Decide geometry once for the whole owner. A winning repaint on
                // a later batch keeps every batch on the native mesh.
                if (alias != character_parts.end() && !(r.shape == Shape::Wheel || rotor(r.shape)))
                    return nullptr;
                if (r.slot == slot)
                    return &r;
                if (slot < 0 || r.slot < 0)
                    return nullptr;
            }
    return nullptr;
}
Catalogue read_pack(View data, const AssetBank& bank, const fs::path& cache) {
    require(data.size() >= 12 && data.size() <= 128 * MiB && !std::memcmp(data.data(), "DKRART01", 8),
            "invalid pack header");
    unsigned size = read32(data, 8);
    require(size <= MiB && size <= data.size() - 12, "invalid manifest size");
    const auto doc = code::parse_document(data.subspan(12, size));
    auto payload = data.subspan(12 + size);
    auto span = [&](const Json& descriptor) {
        const auto start = number(descriptor.at(0), unsigned(payload.size()));
        const auto length = number(descriptor.at(1), unsigned(payload.size() - start));
        require(length > 0, "empty resource");
        return payload.subspan(start, length);
    };
    const auto id = doc.at("id").get<std::string>();
    require(id.size() <= 64 && !id.empty() &&
                id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_.-") == id.npos,
            "invalid pack id");
    const auto& images = doc.at("images");
    const auto& rules = doc.at("rules");
    require(doc.at("schema") == 1 && rules.is_array() && !rules.empty() && rules.size() <= 128 && images.is_object() &&
                !images.empty() && images.size() <= 128,
            "invalid pack tables");
    Catalogue result;
    Json db = {{"configuration",
                {{"configurationVersion", 3},
                 {"hashVersion", 5},
                 {"autoPath", "rt64"},
                 {"defaultOperation", "preload"},
                 {"defaultShift", "none"}}},
               {"textures", Json::array()}};
    struct Emblem {
        std::string digest;
        Bytes pixels;
        std::uint64_t alias = 0;
    };
    std::map<std::string, Emblem> emblems;
    std::set<std::uint64_t> keys;
    for (const auto& [digest, img] : images.items()) {
        const auto bytes = span(img);
        require(bytes.size() <= 64 * MiB && sha256(bytes) == digest && keys.insert(texture_key(digest)).second,
                "incorrect texture digest");
        int w = 0, h = 0, n = 0;
        require(bytes.size() >= 33 && !std::memcmp(bytes.data(), "\211PNG\r\n\032\n", 8) &&
                    stbi_info_from_memory(bytes.data(), int(bytes.size()), &w, &h, &n) && w >= 1 && h >= 1 &&
                    w <= 4096 && h <= 4096 && w == bounded(img.at(2), 1, 4096) && h == bounded(img.at(3), 1, 4096),
                "invalid PNG dimensions");
        result.bytes += std::size_t(w) * h * 4;
        require(result.bytes <= 128 * MiB, "decoded texture budget");
        auto pixels = stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &n, 4);
        require(pixels != nullptr, "invalid PNG");
        stbi_image_free(pixels);
        db["textures"].push_back({{"path", digest + ".png"},
                                  {"hashes", {{"rt64", digest.substr(0, 16)}}},
                                  {"operation", "preload"},
                                  {"shift", "none"}});
    }
    auto key = [&](const Json& d) {
        auto digest = d.get<std::string>();
        require(images.contains(digest), "missing material");
        return texture_key(digest);
    };
    for (const auto& row : rules) {
        auto r = binding(row, bank);
        r.owner = id;
        const auto& lods = row.at("lods");
        require(lods.is_array() && lods.size() <= 3, "LOD limit");
        if (r.slot >= 0) {
            require(lods.empty(), "material cannot replace geometry");
            r.paint = key(row.at("texture"));
            r.shape = Shape::Paint;
        } else {
            require(!lods.empty(), "missing LOD");
            for (const auto& lod : lods) {
                require(lod.is_array() && !lod.empty() && lod.size() <= 64, "material count");
                auto& groups = r.lods.emplace_back();
                unsigned triangles = 0;
                for (const auto& group : lod) {
                    auto& mesh = groups.emplace_back();
                    if (group.contains("opacity"))
                        mesh.opacity = unsigned(bounded(group.at("opacity"), 1, 255));
                    mesh.texture = key(group.at("texture"));
                    if (r.sprite && id == "billboard-sculpted" && group.contains("name") &&
                        ((r.source == "ASSET_SPRITE_OBJECTS_SILVERCOIN" && group.at("name") == "stock-coin-face") ||
                         (r.source == "ASSET_SPRITE_OBJECTS_CHECKPOINTFLAG" &&
                          group.at("name") == "stock-checkpoint-flag"))) {
                        auto& [digest, png, alias] = emblems[r.source];
                        if (png.empty()) {
                            png = stock_emblem(bank, r, alias);
                            digest = sha256(png);
                            if (keys.insert(texture_key(digest)).second)
                                db["textures"].push_back({{"path", digest + ".png"},
                                                          {"hashes", {{"rt64", digest.substr(0, 16)}}},
                                                          {"operation", "preload"},
                                                          {"shift", "none"}});
                        }
                        mesh.texture = texture_key(digest);
                        mesh.rice_alias = alias;
                    }
                    auto vv = span(group.at("vertices")), ii = span(group.at("indices"));
                    require(vv.size() % 24 == 0 && vv.size() / 24 <= 131072 && ii.size() % 12 == 0 &&
                                ii.size() / 12 <= 131072 - triangles,
                            "invalid geometry size");
                    triangles += unsigned(ii.size() / 12);
                    require(vv.size() + ii.size() <= 128 * MiB - result.bytes, "mesh budget");
                    result.bytes += vv.size() + ii.size();
                    for (std::size_t at = 0; at < vv.size(); at += 24) {
                        auto scalar = [&](unsigned o) { return std::bit_cast<float>(read32(vv, at + o)); };
                        Vertex v{scalar(0),  scalar(4),  scalar(8),
                                 scalar(12), scalar(16), grey(float(read32(vv, at + 20)))};
                        require(std::abs(v.x) <= 32767 && std::abs(v.y) <= 32767 && std::abs(v.z) <= 32767 &&
                                    v.u >= 0 && v.u <= 1 && v.v >= 0 && v.v <= 1,
                                "invalid vertex");
                        mesh.vertices.push_back(v);
                    }
                    for (std::size_t i = 0; i < ii.size(); i += 4) {
                        unsigned index = read32(ii, i);
                        require(index < mesh.vertices.size(), "index out of range");
                        mesh.indices.push_back(index);
                    }
                }
            }
        }
        result.add(std::move(r));
    }
    auto folder = sha256(data);
    if (!emblems.empty())
        folder += "-" + std::string(bank.revision());
    const auto database = db.dump();
    const auto populate = [&](const fs::path& directory) {
        const auto target = private_storage_path(directory);
        require(!fs::is_symlink(private_storage_path(directory.parent_path())) && !fs::is_symlink(target),
                "invalid visual cache path");
        fs::create_directories(target);
        for (const auto& [digest, img] : images.items())
            if (!cache_file(directory / (digest + ".png"), span(img)))
                return false;
        for (const auto& [source, emblem] : emblems)
            if (!cache_file(directory / (emblem.digest + ".png"), emblem.pixels))
                return false;
        return cache_file(directory / "rt64.json",
                          View(reinterpret_cast<const std::uint8_t*>(database.data()), database.size()));
    };
    auto dir = cache / folder;
    // An interrupted write to one image or the index used to discard every
    // model in the pack. Rebuild from verified bytes in one bounded sibling.
    // Never overwrite an existing file, follow a link or publish a partial set.
    bool ready = false;
    try {
        ready = populate(dir);
        if (!ready) {
            dir = cache / (folder + "-recovered");
            ready = populate(dir);
            if (ready)
                std::fprintf(stderr, "[visual-assets] recovered damaged cache for %s\n", id.c_str());
        }
    } catch (const CacheUnavailable&) {
        std::fprintf(stderr, "[visual-assets] primary image cache unavailable for %s\n", id.c_str());
    } catch (const fs::filesystem_error& e) {
        std::fprintf(stderr, "[visual-assets] primary cache filesystem error %d for %s\n", e.code().value(),
                     id.c_str());
    }
    if (!ready) {
        // A read-only mods folder or a locked image must not discard every
        // mesh. Use one short, per-profile location, never a shared temp dir.
        const auto art = cache.parent_path();
        const bool profile = cache.filename() == "cache" && art.filename() == "visual-assets" &&
                             art.parent_path().filename() == "mods" && !art.parent_path().parent_path().empty();
        const auto root = profile ? art.parent_path().parent_path() : art;
        require(!root.empty() && !fs::is_symlink(private_storage_path(root)), "invalid visual cache root");
        dir = root / "visual-cache" /
              (folder.substr(0, 32) + (emblems.empty() ? "" : "-" + std::string(bank.revision())));
        try {
            require(populate(dir), "visual recovery copy differs");
        } catch (const CacheUnavailable&) {
            throw Error("The profile's visual cache is not writable or is locked.");
        }
        std::fprintf(stderr, "[visual-assets] verified alternate image cache for %s\n", id.c_str());
    }
    result.directories.push_back(dir);
    return result;
}
std::shared_ptr<const Catalogue> prepare(const fs::path& root, const AssetBank& bank, const code::FrozenSet* packages,
                                         const AssetBank::Overrides* character_assets) {
    auto out = std::make_shared<Catalogue>();
    out->v80 = bank.revision() == "us.v80";
    std::vector<fs::path> packs;
    if (fs::is_directory(root) && !fs::is_symlink(root)) {
        for (const auto& f : fs::directory_iterator(root))
            if (!f.is_symlink() && f.is_regular_file() && f.path().extension() == ".dkrassets")
                packs.push_back(f.path());
    }
    std::sort(packs.begin(), packs.end());
    unsigned priority = 0;
    auto include_pack = [&](View bytes, unsigned rank, unsigned profile_rank = 0, const Authored* authored = nullptr) {
        auto pack = read_pack(bytes, bank, root / "cache");
        require(pack.bytes <= 256 * MiB - out->bytes, "aggregate visual budget");
        const auto& directory = pack.directories.at(0);
        if (std::find(out->directories.begin(), out->directories.end(), directory) != out->directories.end())
            return;
        bool used = false;
        for (auto& [target, group] : pack.rules) {
            // Bundled art may refine only a profile enabled by this package.
            // A disabled category must not reappear through its model.
            for (auto& rule : group) {
                if (profile_rank) {
                    const Rule* selector = nullptr;
                    if (auto it = out->rules.find(target); it != out->rules.end())
                        for (const auto& candidate : it->second)
                            if (candidate.priority == profile_rank && candidate.source == rule.source)
                                selector = &candidate;
                    if (!selector && authored && rule.shape == Shape::Model) {
                        auto it = authored->find(target);
                        if (it != authored->end() && it->second.source == rule.source)
                            selector = &it->second;
                    }
                    if (!selector)
                        continue;
                    rule.settings = selector->settings;
                    rule.vegetation = selector->vegetation || foliage(selector->shape);
                }
                rule.priority = rank;
                out->rules[target].push_back(std::move(rule));
                used = true;
            }
        }
        if (used) {
            out->bytes += pack.bytes;
            out->directories.push_back(directory);
        }
    };
    for (const auto& path : packs) {
        if (++priority > 32)
            break;
        try {
            include_pack(read_file(path, 128 * MiB), priority);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[visual-assets] pack skipped (%s)\n", e.what());
        }
    }
    if (packages)
        for (const auto& p : packages->ordered)
            if (p->modules.contains("visual-assets")) {
                const auto art_rank = ++priority;
                const auto profile_rank = ++priority;
                Authored authored;
                try {
                    authored = profiles(*out, bank, *p, packages->settings.at(p->id), profile_rank);
                } catch (const std::exception& e) {
                    std::fprintf(stderr, "[visual-assets] %s disabled (%s)\n", p->id.c_str(), e.what());
                    continue;
                }
                const auto art = p->resources.find("visual_pack");
                if (art != p->resources.end() && out->directories.size() < 32) {
                    try {
                        include_pack(art->second, art_rank, profile_rank, &authored);
                    } catch (const std::exception& e) {
                        std::fprintf(stderr, "[visual-assets] %s using generated profiles (%s)\n", p->id.c_str(),
                                     e.what());
                    }
                }
            }
    out->sort();
    if (character_assets) {
        out->bind_character_parts(*character_assets,
                                  [&](unsigned section, unsigned id) { return bank.record(section, id); });
        if (out->diagnostics)
            std::fprintf(stderr, "[visual-assets] %zu relocated character vehicle parts\n",
                         out->character_parts.size());
    }
    std::size_t models = 0;
    for (const auto& [target, group] : out->rules)
        if (!group.empty() && group.front().shape == Shape::Model)
            ++models;
    std::fprintf(stderr, "[visual-assets] %s, %zu targets, %zu packs, %zu model targets\n", bank.revision().c_str(),
                 out->rules.size(), out->directories.size(), models);
    return out;
}
} // namespace dkr::visual
