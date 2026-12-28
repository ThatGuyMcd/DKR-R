#include "import.hpp"
#include "arena.hpp"
#include "export.hpp"
#include "mods/legacy_mod_format.hpp"

#include <json/json.hpp>
#include <miniz/miniz.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace dkr::track_lab {
namespace {
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;
using Json = nlohmann::json;
using Color = std::uint32_t;
constexpr std::size_t mapLimit = 0x3000; // custom_tracks.hpp, kObjectMapBufferBytes
constexpr std::size_t modelLimit = 0x100000;

void require(bool ok, const char* reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
std::string utf8(const fs::path& path) {
    auto u = path.u8string();
    return {u.begin(), u.end()};
}

// Manifest entries are package-relative filenames. Never resolve paths outside
// the selected source, including symlinked subfolders and Windows drive paths.
fs::path asset(const fs::path& root, const std::string& name) {
    require(!name.empty() && name.size() <= 512 && name.find('\0') == std::string::npos &&
                name.find_first_of("\\:") == std::string::npos,
            "Use a relative file inside this track.");
    fs::path rel(std::u8string(name.begin(), name.end()));
    require(!rel.has_root_path(), "An asset uses an absolute path.");
    auto file = root;
    for (const auto& part : rel) {
        require(!part.empty() && part != "." && part != "..", "An asset points outside this track.");
        file /= part;
        require(!fs::is_symlink(fs::symlink_status(file)), "Links are not supported inside a track.");
    }
    require(fs::is_regular_file(file), "A file named in the track is missing.");
    auto real = fs::canonical(file);
    auto check = real.lexically_relative(root);
    require(!check.empty() && *check.begin() != "..", "A file is outside this track.");
    return real;
}
Bytes read(const fs::path& path, std::size_t limit) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto n = input.tellg();
    require(n > 0 && std::uintmax_t(n) <= limit, "A track file is empty, missing or too large.");
    Bytes data(static_cast<size_t>(n));
    input.seekg(0);
    require(bool(input.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size()))),
            "The track could not be read.");
    return data;
}
void range(const Bytes& b, std::size_t offset, std::size_t count) {
    require(offset <= b.size() && count <= b.size() - offset, "An asset section exceeds the file size.");
}
std::uint32_t be16(const Bytes& b, std::size_t i) {
    return (std::uint32_t(b[i]) << 8) | b[i + 1];
}
std::size_t be32(const Bytes& b, std::size_t i) {
    return (be16(b, i) << 16) | be16(b, i + 2);
}
int s16(const Bytes& b, std::size_t i) {
    const int n = int(be16(b, i));
    return n >= 32768 ? n - 65536 : n;
}
Vec3 position(const Bytes& b, std::size_t i) {
    return {float(s16(b, i)), float(s16(b, i + 2)), float(s16(b, i + 4))};
}
Bytes inflateAsset(const Bytes& input, std::size_t limit) {
    require(input.size() > 5 && input[4] == 9 && input.size() <= 2 * limit,
            "The track has an invalid compressed asset.");
    auto size = input[0] | (unsigned(input[1]) << 8) | (unsigned(input[2]) << 16) | (unsigned(input[3]) << 24);
    require(size > 0 && size <= limit, "An asset is too large for the game.");
    Bytes b(size);
    require(tinfl_decompress_mem_to_mem(b.data(), b.size(), input.data() + 5, input.size() - 5, 0) == b.size(),
            "A compressed asset is damaged.");
    return b;
}

Color rgba(unsigned r, unsigned g, unsigned b, unsigned a) {
    return r | (g << 8) | (b << 16) | (a << 24);
}
Color decode(const Bytes& b, int px, int format) {
    const auto* p = b.data() + 32;
    if (format == 0)
        return rgba(p[px * 4], p[px * 4 + 1], p[px * 4 + 2], p[px * 4 + 3]);
    if (format == 1) {
        int n = p[px * 2] * 256 + p[px * 2 + 1];
        auto channel = [](int x) { return ((x & 31) * 255 + 15) / 31; };
        return rgba(channel(n >> 11), channel(n >> 6), channel(n >> 1), (n & 1) ? 255 : 0);
    }
    unsigned light = 0, alpha = 255;
    if (format == 2)
        light = p[px];
    if (format == 4) {
        light = p[px * 2];
        alpha = p[px * 2 + 1];
    }
    if (format == 5) {
        light = (p[px] >> 4) * 17;
        alpha = (p[px] & 15) * 17;
    }
    if (format == 3 || format == 6) {
        unsigned nibble = (p[px / 2] >> (px % 2 ? 0 : 4)) & 15;
        if (format == 3)
            light = nibble * 17;
        else {
            light = (nibble >> 1) * 255 / 7;
            alpha = (nibble & 1) ? 255 : 0;
        }
    }
    return rgba(light, light, light, alpha);
}

Tile loadTile(const Bytes& b, bool& converted) {
    constexpr int bits[] = {32, 16, 8, 4, 16, 8, 4};
    range(b, 0, 32);
    int w = b[0], h = b[1], fmt = b[2] & 15;
    require(w && h && b[0x12] && fmt <= 6 && !b[0x1d], "A texture needs an uncompressed colour or greyscale image.");
    const std::size_t bytes = (w * h * bits[fmt] + 7) / 8;
    range(b, 32, bytes);
    require(be16(b, 0x16) >= 32 + bytes, "A texture frame is shorter than its image.");
    Tile t;
    if (fmt == 1 && b[0x12] == 1 && b.size() <= 4128)
        t.sourceTexture = b;
    converted |= t.sourceTexture.empty();
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const int px = (2 * x + 1) * w / 64;
            const int py = (2 * y + 1) * h / 64;
            t.pixels[y * 32 + x] = decode(b, py * w + px, fmt);
        }
    return t;
}

// A sidecar is optional. Verify the archive against this track and its original
// tiles before linking any member. Keep the source read-only and never extract
// files into the creator's working directory.
bool linkHD(Project& p, const fs::path& root, const Json& descriptor) {
    try {
        const auto name = p.id + "-hd.zip";
        if (descriptor.at("file") != name)
            return false;
        auto path = asset(root.parent_path(), name);
        auto bytes = read(path, 68 * mods::MiB);
        struct Reader {
            mz_zip_archive zip{};
            ~Reader() {
                mz_zip_reader_end(&zip);
            }
        } archive;
        auto zip = &archive.zip;
        if (!mz_zip_reader_init_mem(zip, bytes.data(), bytes.size(), 0) || mz_zip_reader_get_num_files(zip) > 512)
            return false;
        mz_zip_archive_file_stat stat{};
        const int stamp = mz_zip_reader_locate_file(zip, "dkr-r-track.json", nullptr, MZ_ZIP_FLAG_CASE_SENSITIVE);
        if (stamp < 0 || !mz_zip_reader_file_stat(zip, stamp, &stat) || stat.m_uncomp_size > 256 * 1024)
            return false;
        Bytes data(static_cast<std::size_t>(stat.m_uncomp_size));
        if (!mz_zip_reader_extract_to_mem(zip, stamp, data.data(), data.size(), 0))
            return false;
        auto info = Json::parse(data.begin(), data.end(), [](int depth, Json::parse_event_t, Json&) {
            require(depth < 12, "Invalid HD pack.");
            return true;
        });
        auto& entries = info.at("textures");
        if (info.at("schemaVersion") != 1 || info.at("track") != p.id || !entries.is_array() || entries.empty() ||
            entries.size() > p.tiles.size())
            return false;
        Bytes payload;
        for (auto& tile : p.tiles) {
            auto& b = tile.sourceTexture;
            if (b.empty())
                return false;
            for (int shift : {24, 16, 8, 0})
                payload.push_back(static_cast<std::uint8_t>(b.size() >> shift));
            payload.insert(payload.end(), b.begin(), b.end());
        }
        const auto digest = mods::sha256(payload).substr(0, 16);
        if (info.at("textureDigest") != digest || descriptor.at("textureDigest") != digest)
            return false;
        std::set<std::size_t> linked;
        for (auto& entry : entries) {
            const auto ordinal = entry.at("ordinal").get<std::size_t>();
            if (ordinal >= p.tiles.size() || !linked.insert(ordinal).second)
                return false;
            const auto id = tile_identity(p.tiles[ordinal].sourceTexture);
            if (id.empty() || entry.at("identity") != id)
                return false;
            auto member = "Diddy Kong Racing#" + id + "_all.png";
            if (mz_zip_reader_locate_file(zip, member.c_str(), nullptr, MZ_ZIP_FLAG_CASE_SENSITIVE) < 0)
                return false;
        }
        for (auto i : linked)
            p.tiles[i].hdPath = utf8(path);
        return true;
    } catch (const std::exception&) {
        return false;
    }
}
struct Reference {
    int tile{-1}, surface{}, width{32}, height{32};
};

// The model's vertices are per batch, while UVs belong to triangle corners.
// Retain UV seams, vertex colours and collision flags without welding nearby floors.
void model(Project& p, const Bytes& b, bool& converted) {
    range(b, 0, 0x4c);
    const auto textures = be32(b, 0), segments = be32(b, 4);
    const auto nt = be16(b, 0x18), ns = be16(b, 0x1a);
    require(nt <= 255 && ns > 0 && ns <= 256, "Unsupported texture or segment count.");
    range(b, textures, 8 * nt);
    range(b, segments, 0x44 * ns);
    std::vector<Reference> material;
    for (unsigned i = 0; i < nt; ++i) {
        auto at = textures + 8 * i;
        auto id = be32(b, at);
        require(id >= 0x7000 && id - 0x7000 < p.tiles.size(),
                "The model uses stock or missing artwork. Only self-contained track artwork can be imported.");
        require(b[at + 4] && b[at + 5], "The model has an empty texture slot.");
        material.push_back({int(id - 0x7000), b[at + 7], b[at + 4], b[at + 5]});
    }
    Reference plain;
    std::size_t batches = 0;
    auto& mesh = p.mesh;
    for (unsigned i = 0; i < ns; ++i) {
        const auto at = segments + 0x44 * i;
        const auto verts = be32(b, at), tris = be32(b, at + 4), groups = be32(b, at + 12);
        const auto nv = be16(b, at + 0x1c), nf = be16(b, at + 0x1e), ng = be16(b, at + 0x20);
        batches += ng;
        require(nv <= 32767 && nf <= 32767 && ng <= 32767 && batches <= 65536 && mesh.faces.size() + nf <= 24576,
                "This mesh is too large for the editor.");
        range(b, verts, nv * 10);
        range(b, tris, nf * 16);
        range(b, groups, (ng + 1) * 12);
        require(be16(b, groups + 4) == 0 && be16(b, groups + ng * 12 + 4) == nf, "Some model triangles have no batch.");
        std::map<std::tuple<int, int, int, int, int>, int> vertices;
        for (unsigned j = 0; j < ng; ++j) {
            const auto group = groups + 12 * j;
            unsigned tex = b[group];
            const auto vi = be16(b, group + 2), first = be16(b, group + 4), end = be16(b, group + 16);
            const auto flags = be32(b, group + 8);
            require(first <= end && end <= nf && vi <= nv && (tex == 255 || tex < material.size()),
                    "Invalid mesh batch or material index.");
            if (first == end)
                continue;
            if (tex == 255 && plain.tile < 0) {
                require(p.tiles.size() < 255, "This track needs a spare slot for untextured faces.");
                plain.tile = int(p.tiles.size());
                p.tiles.emplace_back().pixels.fill(0xffffffffu);
            }
            const Reference& ref = tex == 255 ? plain : material[tex];
            int surface = flags & 0x200 ? 255 : flags & 0x100 ? 17 : ref.surface;
            require(surface <= 18 || surface == 255, "This model has an unsupported surface.");
            converted |= bool(flags & ~0x4310u);
            for (unsigned k = first; k < end; ++k) {
                const auto tri = tris + 16 * k;
                int corner[3]{};
                for (int v = 0; v < 3; ++v) {
                    auto index = vi + b[tri + 1 + v];
                    require(index < nv, "A triangle refers to a missing vertex.");
                    int u = s16(b, tri + 4 + v * 4), t = s16(b, tri + 6 + v * 4);
                    auto key = std::tuple{int(index), u, t, ref.width, ref.height};
                    auto [it, inserted] = vertices.try_emplace(key, int(mesh.vertices.size()));
                    if (inserted) {
                        auto a = verts + index * 10;
                        mesh.vertices.push_back({position(b, a), float(u) / (32 * ref.width),
                                                 float(t) / (32 * ref.height),
                                                 rgba(b[a + 6], b[a + 7], b[a + 8], b[a + 9])});
                    }
                    corner[v] = it->second;
                }
                // An ordinary, visible wall may share the collision type of a
                // hidden one. Keep this editor-only distinction across a fork.
                const unsigned visibleWall = surface == 17 && !(flags & 0x100u) ? 0x10000u : 0u;
                mesh.faces.push_back(
                    {corner[0], corner[1], corner[2], ref.tile, surface,
                     unsigned(flags & 0x4010u) | visibleWall | originalTriangle | (unsigned(b[tri]) << 24)});
            }
        }
    }
    require(!mesh.faces.empty(), "The source has no editable triangles.");
}

struct MapData {
    std::vector<Object> objects;
    std::map<int, Object> starts, nodes;
    std::map<int, Point> gates;
    std::map<int, std::array<Vec3, 4>> lanes;
    std::set<std::pair<int, int>> links;
    std::set<int> nests;
    std::map<int, std::size_t> deposits;
    std::map<int, float> portraits;
    std::set<int> drops, approaches;
    int eggs{}, extras{}, spawners{};
    bool supported{true};
};

void parseMap(MapData& maps, const Bytes& payload, const Project& project, Bytes* lowered = nullptr) {
    const auto& mode = project.mode;
    auto b = inflateAsset(payload, mapLimit);
    range(b, 0, 16);
    const auto size = be32(b, 0);
    range(b, 16, size);
    const auto end = size + 16;
    bool changed = false;
    for (std::size_t i = 16; i < end;) {
        require(end - i >= 8, "An object has an incomplete header.");
        const int id = b[i] + ((int(b[i + 1]) & 0x80) << 1);
        const std::size_t len = b[i + 1] & 63;
        require(len >= 8 && len <= end - i, "An object has an invalid size.");
        const auto xyz = position(b, i + 2);
        auto yaw = [&](int off) { return float((b[i + off] & 63) * (360. / 64)); };
        auto exact = [&](size_t n) { require(len == n, "An object does not match its type."); };
        if (mode == "hub")
            require(id == 20 || id == 28 || id == 83 || id == 111 || id == 204 || id == 208,
                    "Free drive supports a single start, pickups and zippers. Linked hubs cannot be imported.");
        switch (id) {
        case 20: {
            exact(12);
            require(b[i + 9] == 0, "Only entrance zero can be used for a stand-alone course.");
            // A forced setup vehicle overrides the level header in solo play.
            // Rebuild such starts if they conflict with the selected vehicles.
            if (b[i + 11] != 255 &&
                (b[i + 11] != project.defaultVehicle || project.vehicles != (1 << project.defaultVehicle)))
                maps.supported = false;
            int index = b[i + 8];
            require(index < 8 && maps.starts.emplace(index, Object{"start", xyz, yaw(10), index}).second,
                    "Duplicate or invalid player start.");
            break;
        }
        case 24: {
            exact(28);
            if (!uses_gates(project) || b[i + 26] || b[i + 23]) {
                maps.supported = false;
                break;
            }
            int index = b[i + 9];
            const int scale = b[i + 8];
            require(scale > 0 && index < 127, "Invalid checkpoint size or index.");
            Point p{xyz, float(scale * 8)};
            p.pos.y -= 14;
            auto signedByte = [&](int k) { return b[i + k] < 128 ? int(b[i + k]) : int(b[i + k]) - 256; };
            const int side = signedByte(14) - signedByte(11);
            if (side)
                p.bank = -std::asin(std::clamp(float(signedByte(18) - signedByte(15)) / side, -1.f, 1.f)) * 57.29578f;
            const float angle = yaw(10) * (.01745329252f), unit = std::max(5, scale) / 32.f;
            for (int lane = 0; lane < 4; ++lane) {
                const float offset = signedByte(11 + lane) * unit;
                maps.lanes[index][lane] = {xyz.x + offset * std::cos(angle), xyz.y + signedByte(15 + lane) * unit,
                                           xyz.z - offset * std::sin(angle)};
            }
            require(maps.gates.emplace(index, p).second, "Duplicate race checkpoint.");
            break;
        }
        case 27: {
            exact(16);
            int node = b[i + 9];
            require(node < 128 && b[i + 8] <= 7 && maps.nodes.emplace(node, Object{"node", xyz, 0, b[i + 8]}).second,
                    "Invalid AI node.");
            for (int k = 10; k <= 13; ++k)
                if (b[i + k] != 255)
                    maps.links.emplace(std::min(node, int(b[i + k])), std::max(node, int(b[i + k])));
            break;
        }
        case 28:
            exact(12);
            require(b[i + 9] <= 4, "Unknown balloon type.");
            maps.objects.push_back({"balloon", xyz, 0, b[i + 9]});
            break;
        case 40:
        case 83:
            exact(8);
            if (id == 40) {
                require(mode == "bananas", "A banana spawner needs a banana banking arena.");
                ++maps.spawners;
            }
            maps.objects.push_back({"banana", xyz});
            break;
        case 41: {
            exact(10);
            const int player = int(b[i + 8]) - 1;
            require(mode == "bananas" && player >= 0 && player < 4 &&
                        maps.deposits.emplace(player, maps.objects.size()).second,
                    "Each treasure chest needs a different player number from 1 to 4.");
            maps.objects.push_back({"deposit", xyz, 0, player});
            break;
        }
        case 111:
        case 204:
        case 208:
            exact(12);
            maps.objects.push_back({"zipper", xyz, yaw(10), id == 111 ? 2 : id == 208 ? 1 : 0});
            break;
        case 95:
            exact(8);
            ++maps.eggs;
            maps.objects.push_back({"egg", xyz});
            break;
        case 96: {
            exact(16);
            const int player = int(be16(b, i + 14));
            require(player < 4, "Unknown portrait owner.");
            if (mode == "bananas") {
                require(maps.portraits.emplace(player, yaw(13)).second, "Duplicate treasure portrait.");
                break;
            }
            auto target = xyz;
            target.y -= 4;
            require(maps.nests.insert(player).second, "Invalid nest number.");
            maps.objects.push_back({"nest", target, yaw(13), player});
            break;
        }
        case 228:
            exact(10);
            require(mode == "eggs" && b[i + 9] < 4 && (b[i + 8] == 0 || b[i + 8] == 2), "Unknown egg target.");
            (b[i + 8] == 0 ? maps.drops : maps.approaches).insert(b[i + 9]);
            if (lowered) {
                const auto nest = std::find_if(project.objects.begin(), project.objects.end(), [&](const Object& o) {
                    return o.type == "nest" && o.value == b[i + 9];
                });
                require(nest != project.objects.end(), "Missing nest for an egg AI target.");
                const auto y = std::lround(nest->pos.y) + egg_target_lift(project.vehicles, b[i + 8]);
                require(y >= -32768 && y <= 32767, "Lower the nest so its target fits in the game world.");
                if (xyz.y > y) {
                    b[i + 4] = static_cast<std::uint16_t>(y) >> 8;
                    b[i + 5] = static_cast<std::uint8_t>(y);
                    changed = true;
                }
            }
            break;
        case 71:
            exact(12);
            if (uses_gates(project) && (b[i + 10] == 0 || b[i + 10] == 4))
                maps.objects.push_back({b[i + 10] ? "loop_in" : "loop_out", xyz, yaw(9)});
            else
                maps.supported = false;
            break;
        case 35:
            exact(12);
            ++maps.extras;
            break;
        case 148:
            exact(50);
            ++maps.extras;
            break;
        default:
            maps.supported = false;
            break;
        }
        i += len;
    }
    if (lowered && changed)
        *lowered = std::move(b);
}

// Map the supported actor types onto editor controls. Keep the raw maps for
// mesh-only edits so the original lane tuning, flythrough and links survive.
bool readMaps(Project& p, SourceGuides* guides = nullptr) {
    MapData data;
    parseMap(data, p.sourceStructure, p);
    parseMap(data, p.sourceCollectables, p);
    for (auto [a, b] : data.links) {
        require(data.nodes.count(a) && data.nodes.count(b), "An arena link points to a missing node.");
        if (guides && arena_nodes(p))
            guides->links.push_back({data.nodes.at(a).pos, data.nodes.at(b).pos});
    }
    const int starts = start_slots(p);
    require(int(data.starts.size()) == starts, "The source needs every player start.");
    for (int i = 0; i < starts; ++i) {
        require(data.starts.count(i), "The start grid has a gap.");
        p.objects.push_back(data.starts.at(i));
    }
    if (uses_gates(p)) {
        for (auto& [index, point] : data.gates) {
            require(index == int(p.samples.size()), "The checkpoint sequence has a gap.");
            p.samples.push_back(point);
            if (guides)
                guides->lanes.push_back(data.lanes.at(index));
        }
    } else if (arena_nodes(p)) {
        for (auto& [index, node] : data.nodes) {
            p.objects.push_back(node);
            p.samples.push_back({node.pos});
        }
        if (p.mode == "bananas") {
            require(data.deposits.size() == 4 && data.spawners,
                    "Banana banking needs four chests and a respawning banana.");
            for (auto [player, index] : data.deposits) {
                auto& chest = data.objects[index];
                if (data.portraits.count(player))
                    chest.yaw = data.portraits.at(player);
                const bool tagged = std::any_of(data.nodes.begin(), data.nodes.end(), [&](const auto& entry) {
                    const auto& node = entry.second;
                    return node.value == player + 4 && std::hypot(node.pos.x - chest.pos.x, node.pos.y - chest.pos.y,
                                                                  node.pos.z - chest.pos.z) < depositRadius;
                });
                require(tagged, "A treasure chest has no matching AI destination within 225 units.");
            }
        }
    } else if (p.mode == "hub") {
        // A free-drive map has no gates. Give the editor a small guide around
        // the start without creating additional gameplay objects.
        const auto start = p.objects.front().pos;
        const float x = std::clamp(start.x, -32200.f, 32200.f);
        const float z = std::clamp(start.z, -32200.f, 32200.f);
        p.samples = {
            {{x + 400, start.y, z}}, {{x, start.y, z - 400}}, {{x - 400, start.y, z}}, {{x, start.y, z + 400}}};
    } else {
        require(data.nests.size() == 4 && data.eggs, "The egg arena needs a source and four nests.");
        require(data.drops.size() == 4 && data.approaches.size() == 4,
                "Each nest needs an AI approach and drop point.");
        for (auto& start : p.objects)
            p.samples.push_back({start.pos});
    }
    require(p.samples.size() >= 4 && p.samples.size() <= 127, "Import needs 4 to 127 checkpoints or arena nodes.");
    p.objects.insert(p.objects.end(), data.objects.begin(), data.objects.end());
    p.route = p.samples;
    return data.supported && (p.mode == "eggs" || (!data.eggs && data.nests.empty())) &&
           (uses_gates(p) || data.gates.empty());
}
bool equal(Vec3 a, Vec3 b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
bool equalPoint(const Point& a, const Point& b) {
    return equal(a.pos, b.pos) && a.width == b.width && std::abs(a.bank - b.bank) < .0001f &&
           a.laneOffset == b.laneOffset && a.surface == b.surface;
}
bool equalObject(const Object& a, const Object& b) {
    return a.type == b.type && equal(a.pos, b.pos) && a.yaw == b.yaw && a.value == b.value;
}
} // namespace

static bool matchesSource(const Project& p, SourceGuides* guides) {
    if (p.sourceStructure.empty() || p.sourceCollectables.empty() || !valid_mode(p.mode) || !valid_vehicles(p))
        return false;
    try {
        Project original;
        original.mode = p.mode;
        original.defaultVehicle = p.defaultVehicle;
        original.vehicles = p.vehicles;
        original.sourceStructure = p.sourceStructure;
        original.sourceCollectables = p.sourceCollectables;
        return readMaps(original, guides) &&
               std::equal(p.objects.begin(), p.objects.end(), original.objects.begin(), original.objects.end(),
                          equalObject) &&
               std::equal(p.route.begin(), p.route.end(), original.route.begin(), original.route.end(), equalPoint) &&
               std::equal(p.samples.begin(), p.samples.end(), original.samples.begin(), original.samples.end(),
                          equalPoint);
    } catch (const std::exception&) {
        return false;
    }
}

bool reuse_maps(const Project& p) {
    return matchesSource(p, nullptr);
}
Bytes ground_egg_targets(const Project& p, const Bytes& payload) {
    Bytes out;
    if (p.mode == "eggs" && p.vehicles != 4 && p.sourceHeader.size() == 200 && p.sourceHeader[0x4e] == 4) {
        MapData data;
        parseMap(data, payload, p, &out);
    }
    return out;
}
SourceGuides source_guides(const Project& p) {
    SourceGuides guides;
    if (!matchesSource(p, &guides))
        return {};
    return guides;
}

bool import_map(const fs::path& folder, Project& result, std::string& message) {
    message.clear();
    try {
        const auto root = fs::canonical(folder);
        auto data = read(asset(root, "manifest.json"), 512 * 1024);
        const auto doc = Json::parse(data.begin(), data.end(), [](int depth, Json::parse_event_t, Json&) {
            require(depth < 24, "The manifest is nested too deeply.");
            return true;
        });
        const auto version = doc.at("schemaVersion").get<int>();
        require(version == 1 || version == 2, "Unsupported track format.");
        require(!doc.contains("levelLinks") || doc.at("levelLinks").empty(),
                "This track links to another level. Linked levels cannot be copied yet.");
        const auto& entries = doc.at("adds");
        require(entries.is_array() && entries.size() <= 300, "Unsupported track asset list.");
        Project p;
        p.customMesh = true;
        p.rails = false;
        p.steps = 1;
        p.base = utf8(root);
        p.id = doc.at("id").get<std::string>();
        p.name = doc.at("name").get<std::string>();
        p.author = doc.value("author", std::string{});
        p.description = doc.value("description", std::string{});
        require(!p.id.empty() && p.id.size() <= 64 &&
                    p.id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_") == std::string::npos,
                "Invalid track ID.");
        require(!p.name.empty() && p.name.size() <= 120, "Invalid track name.");
        bool converted = false;
        Bytes header, geometry;
        for (auto& entry : entries) {
            auto kind = entry.at("section").get<std::string>();
            auto path = asset(root, entry.at("file").get<std::string>());
            if (kind == "LEVEL_HEADERS") {
                require(header.empty(), "Duplicate level header.");
                header = read(path, 200);
            } else if (kind == "LEVEL_MODELS") {
                require(geometry.empty(), "Duplicate level model.");
                geometry = inflateAsset(read(path, 2 * modelLimit), modelLimit);
            } else if (kind == "LEVEL_OBJECT_MAPS") {
                auto slot = entry.at("slot").get<std::string>();
                require(slot == "structure" || slot == "collectables", "Unknown object slot.");
                auto& dest = slot == "structure" ? p.sourceStructure : p.sourceCollectables;
                require(dest.empty(), "Duplicate object slot.");
                dest = read(path, 2 * mapLimit);
            } else if (kind == "TEXTURES_3D") {
                require(p.tiles.size() < 255, "This track uses too many textures.");
                p.tiles.push_back(loadTile(read(path, 1024 * 1024), converted));
            } else
                require(kind == "TEXTURES_2D" || kind == "SPRITES", "Unsupported track asset type.");
        }
        require(header.size() == 200, "This track needs a full level header.");
        p.mode.clear();
        for (const auto& [id, mode] : mode_ids)
            if (header[0x4c] == id)
                p.mode = mode;
        require(valid_mode(p.mode), "This level type cannot be edited as a stand-alone track.");
        if (p.mode == "boss")
            p.boss = header[0xb8];
        p.defaultVehicle = header[0x4d];
        p.vehicles = header[0x4e];
        require(valid_vehicles(p), "Check the default vehicle, allowed vehicles and boss selection.");
        p.laps = std::clamp(int(header[0x4b]), 1, 5);
        p.musicId = header[0x52];
        p.sourceHeader = header;
        if (doc.contains("music")) {
            const auto& music = doc.at("music");
            require(music.value("codec", std::string{}) == "wav", "This song needs conversion to a PCM WAV first.");
            auto path = asset(root, music.at("file").get<std::string>());
            require(path.extension() == ".wav" && fs::file_size(path) <= 64 * 1024 * 1024,
                    "Choose a WAV of 64 MiB or less.");
            p.music = utf8(path);
            p.sourceMusic = music.dump();
        }
        const bool linked = doc.contains("hdTexturePack") && linkHD(p, root, doc.at("hdTexturePack"));
        model(p, geometry, converted);
        p.textureSides = TextureSides::Original;
        bool retain = readMaps(p);
        if (!retain) {
            p.sourceStructure.clear();
            p.sourceCollectables.clear();
        }
        message = "Imported a copy. Export rebuilds level settings and minimap.";
        if (converted)
            message += " Unsupported materials are simplified for editing.";
        if (doc.contains("hdTexturePack"))
            message += linked ? " HD artwork links to the original ZIP."
                              : " HD pack missing or incompatible. Imported base textures only.";
        if (!p.music.empty())
            message += " Music links to the original WAV.";
        message += retain ? " Editing objects or AI replaces original actor maps."
                          : " Unsupported actors, vehicle overrides or alternate paths excluded.";
        if (p.mode == "bananas")
            message += " Rebuilding the object map makes all bananas respawn.";
        result = std::move(p);
        return true;
    } catch (const Json::exception&) {
        message = "Check manifest.json. A required field is missing or invalid.";
    } catch (const fs::filesystem_error&) {
        message = "Select a readable .dkrmap folder with all its assets.";
    } catch (const std::exception& e) {
        message = e.what();
    }
    return false;
}
} // namespace dkr::track_lab
