#include "export.hpp"
#include "included_export.hpp"
#include "props.hpp"
#include "race_billboard.hpp"
#include "arena.hpp"
#include "import.hpp"
#include "workshop.hpp"

#include "mods/legacy_mod_format.hpp"

#include <json/json.hpp>
#include <miniz/miniz.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace dkr::track_lab {
namespace {
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;
using Json = nlohmann::json;
constexpr double degrees = 3.14159265358979323846 / 180.0;
constexpr std::size_t textureTable = 0x50, segmentSize = 0x44;

void require(bool ok, const std::string& why) {
    if (!ok)
        throw std::runtime_error(why);
}

// Level structures use big endian fields. Only the five-byte game container
// and the framing of the stored DEFLATE prefix use little endian fields.
void put16(Bytes& data, std::size_t at, std::uint16_t n) {
    data[at] = n >> 8;
    data[at + 1] = n & 255;
}
void put32(Bytes& data, std::size_t at, std::uint32_t n) {
    put16(data, at, n >> 16);
    put16(data, at + 2, n & 65535);
}
std::size_t align16(std::size_t n) {
    return (n + 15U) & ~std::size_t(15);
}
std::size_t reserve_block(Bytes& data, std::size_t count) {
    const auto at = data.size();
    data.resize(align16(at + count));
    return at;
}
Bytes packed(const Bytes& blob, std::size_t prefix = 0) {
    const auto n = blob.size();
    Bytes out{std::uint8_t(n), std::uint8_t(n >> 8), std::uint8_t(n >> 16), std::uint8_t(n >> 24), 9};
    if (prefix) {
        // The runtime must be able to patch the texture and minimap indices
        // at fixed offsets. BFINAL=0, BTYPE=00, LEN, complement, then data.
        require(prefix < n && prefix <= 0xffff, "The model texture table is too large.");
        out.insert(out.end(), {0, std::uint8_t(prefix), std::uint8_t(prefix >> 8), std::uint8_t(~prefix),
                               std::uint8_t(~prefix >> 8)});
        out.insert(out.end(), blob.begin(), blob.begin() + prefix);
    }
    std::size_t length = 0;
    std::unique_ptr<void, decltype(&mz_free)> encoded(
        tdefl_compress_mem_to_heap(blob.data() + prefix, n - prefix, &length, TDEFL_DEFAULT_MAX_PROBES), mz_free);
    require(encoded && length, "Could not compress track data.");
    const auto* p = static_cast<const std::uint8_t*>(encoded.get());
    out.insert(out.end(), p, p + length);
    return out;
}

struct Package {
    Json manifest;
    std::map<std::string, Bytes> files;
    Bytes hd;

    void add(const std::string& section, const std::string& file, Bytes bytes, const std::string& slot = {}) {
        Json entry{{"section", section}, {"file", file}};
        if (!slot.empty())
            entry["slot"] = slot;
        manifest["adds"].push_back(entry);
        files.emplace(file, std::move(bytes));
    }
};

using Position = std::array<int, 3>;
using Box = std::array<int, 6>;
using Normal = std::array<double, 3>;
Position quantize(Vec3 p) {
    auto coord = [](float value) {
        require(std::isfinite(value) && std::abs(value) <= 32760, "Move the track or object closer to the origin.");
        return static_cast<int>(std::lround(value));
    };
    return {coord(p.x), coord(p.y), coord(p.z)};
}
Normal normal(Position a, Position b, Position c) {
    Normal u{}, v{};
    for (int i = 0; i < 3; ++i) {
        u[i] = b[i] - a[i];
        v[i] = c[i] - a[i];
    }
    Normal n{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    const double mag = std::hypot(n[0], n[1], n[2]);
    require(mag > 0, "A face collapses on the game grid. Move its vertices apart or remove it.");
    for (auto& v : n)
        v /= mag;
    return n;
}
Box bounds(const std::vector<Position>& vertices) {
    Box out{32767, 32767, 32767, -32768, -32768, -32768};
    for (auto p : vertices)
        for (int i = 0; i < 3; ++i) {
            out[i] = std::min(out[i], p[i]);
            out[i + 3] = std::max(out[i + 3], p[i]);
        }
    return out;
}

struct Triangle {
    std::array<int, 3> vertex{};
    Normal n{};
    int texture{}, flags{}, width{}, height{};
    std::uint8_t triangleFlags{};
    int sign{-1};
    Position pivot{};
};
struct Segment {
    std::vector<Triangle> faces;
    Box box{};
    std::size_t header{};
};

// Split in world space rather than in draw order. The collision search stops
// after ten candidate boxes. A single box for a whole material wastes a slot
// everywhere, including on a bridge underneath the selected road.
void partition(std::vector<Segment>& out, std::vector<Triangle> faces, const std::vector<Position>& points,
               int groups) {
    if (groups == 1) {
        std::stable_sort(faces.begin(), faces.end(), [](const Triangle& a, const Triangle& b) {
            // The game draws solid batches first, then alpha-tested foliage,
            // fences and signs in its cutout pass.
            return std::tuple{a.flags & 0x10, a.flags, a.texture, a.sign} <
                   std::tuple{b.flags & 0x10, b.flags, b.texture, b.sign};
        });
        std::vector<Position> corners;
        for (const auto& f : faces)
            for (int i : f.vertex)
                corners.push_back(points[i]);
        // Culling still uses static segment bounds. Enclose every orientation.
        for (const auto& face : faces)
            if (face.sign >= 0)
                for (int index : face.vertex) {
                    const auto& v = points[index];
                    const auto& center = face.pivot;
                    const int radius = int(std::ceil(std::hypot(v[0] - center[0], v[1] - center[1], v[2] - center[2])));
                    for (int side : {-1, 1}) {
                        Position extent = center;
                        for (auto& coord : extent) {
                            coord += side * radius;
                            require(std::abs(coord) <= 32760, "Move this billboard further inside the course limits.");
                        }
                        corners.push_back(extent);
                    }
                }
        Box box = bounds(corners);
        if (box[1] == box[4])
            ++box[4];
        out.push_back({std::move(faces), box});
        return;
    }
    auto centroid = [&](const Triangle& f, int axis) {
        return points[f.vertex[0]][axis] + points[f.vertex[1]][axis] + points[f.vertex[2]][axis];
    };
    int axis = 0, span = -1;
    for (int i = 0; i < 3; ++i) {
        auto [lo, hi] = std::minmax_element(faces.begin(), faces.end(),
                                            [&](auto& a, auto& b) { return centroid(a, i) < centroid(b, i); });
        const int width = centroid(*hi, i) - centroid(*lo, i);
        if (width > span) {
            axis = i;
            span = width;
        }
    }
    std::stable_sort(faces.begin(), faces.end(),
                     [&](auto& a, auto& b) { return centroid(a, axis) < centroid(b, axis); });
    auto middle = faces.begin() + faces.size() * (groups / 2) / groups;
    partition(out, {faces.begin(), middle}, points, groups / 2);
    partition(out, {middle, faces.end()}, points, groups - groups / 2);
}

// Every internal node splits a contiguous range of segment indices. A missing
// child denotes a single drawable leaf, never the current node itself.
int write_tree(Bytes& blob, const std::vector<Segment>& segments, std::size_t base, int& next, int lo, int end) {
    if (end - lo < 2)
        return -1;
    const int node = next++;
    const auto at = base + node * 8;
    int mid = (lo + end) / 2;
    double largest = -std::numeric_limits<double>::infinity();
    for (int axis = 0; axis < 3; ++axis) {
        double left = 0, right = 0;
        for (int i = lo; i < end; ++i) {
            const auto& b = segments[i].box;
            (i < mid ? left : right) += (b[axis] + b[axis + 3]) * .5;
        }
        left /= mid - lo;
        right /= end - mid;
        if (right - left > largest) {
            largest = right - left;
            blob[at + 4] = axis;
            put16(blob, at + 6, std::lround((left + right) * .5));
        }
    }
    blob[at + 5] = mid;
    put16(blob, at, write_tree(blob, segments, base, next, lo, mid));
    put16(blob, at + 2, write_tree(blob, segments, base, next, mid, end));
    return node;
}

// Match Track Lab's collision_facets over quantized positions. Runtime builds
// the plane adjoining each edge from these neighbours. Same-direction edges
// and faces folded back on each other can produce a wall across the course.
void write_facets(Bytes& blob, const Segment& segment, const std::vector<Position>& points) {
    const auto& faces = segment.faces;
    const auto base = reserve_block(blob, 8 * faces.size());
    put32(blob, segment.header + 0x14, base);
    auto near = [&](int a, int b) {
        for (int k = 0; k < 3; ++k)
            if (std::abs(points[a][k] - points[b][k]) > 3)
                return false;
        return true;
    };
    for (std::size_t i = 0; i < faces.size(); ++i) {
        const auto& f = faces[i];
        put16(blob, base + i * 8, i);
        for (int edge = 0; edge < 3; ++edge) {
            std::size_t other = i;
            for (std::size_t j = 0; j < faces.size() && other == i; ++j) {
                const auto& g = faces[j];
                if (i == j || (g.flags & 0x200) || std::inner_product(f.n.begin(), f.n.end(), g.n.begin(), 0.0) < -.95)
                    continue;
                for (int k = 0; k < 3; ++k)
                    if (near(f.vertex[edge], g.vertex[(k + 1) % 3]) && near(f.vertex[(edge + 1) % 3], g.vertex[k]))
                        other = j;
            }
            put16(blob, base + i * 8 + 2 + edge * 2, other);
        }
    }
}

// Take whole texture repeats off each face as a unit. The s16 fixed-point
// values keep seam continuity even after a long run of tiled road.
std::array<int, 3> uv_axis(const Triangle& face, const Mesh& mesh, bool vertical) {
    std::array<double, 3> values{};
    for (int k = 0; k < 3; ++k) {
        const auto& v = mesh.vertices[face.vertex[k]];
        values[k] = vertical ? v.v : v.u;
        require(std::isfinite(values[k]), "A texture coordinate is missing.");
    }
    auto [lo, hi] = std::minmax_element(values.begin(), values.end());
    const double scale = 32. * (vertical ? face.height : face.width);
    const double offset = *lo * scale >= -32768 && *hi * scale <= 32767 ? 0 : std::round((*lo + *hi) * .5);
    std::array<int, 3> result{};
    for (int k = 0; k < 3; ++k) {
        const double value = (values[k] - offset) * scale;
        require(value >= -32768 && value <= 32767,
                "A face repeats the tile too many times. Add a cut or stretch the UVs.");
        result[k] = std::lround(value);
    }
    return result;
}

void write_geometry(Bytes& blob, const Segment& seg, const Mesh& mesh, const std::vector<Position>& points) {
    Bytes batches, vertices, triangles;
    int opaque = 0;
    auto batch = [&](int texture, int flags) {
        const auto at = batches.size();
        batches.resize(at + 12);
        batches[at] = texture;
        put16(batches, at + 2, vertices.size() / 10);
        put16(batches, at + 4, triangles.size() / 16);
        put32(batches, at + 8, flags);
    };
    std::size_t i = 0;
    while (i < seg.faces.size()) {
        const auto& start = seg.faces[i];
        batch(start.texture, start.flags);
        if (!(start.flags & 0x10))
            ++opaque;
        std::vector<int> local;
        const auto end = std::min(i + 16, seg.faces.size());
        while (i < end && local.size() <= (start.sign >= 0 ? 19u : 21u)) {
            const auto& face = seg.faces[i];
            if (face.texture != start.texture || face.flags != start.flags || face.sign != start.sign)
                break;
            const auto at = triangles.size();
            triangles.resize(at + 16);
            // Two-sided rendering changes only the F3DDKR triangle byte.
            // The collision planes, winding and batch flags stay intact.
            triangles[at] = face.triangleFlags;
            const auto u = uv_axis(face, mesh, false), v = uv_axis(face, mesh, true);
            for (int k = 0; k < 3; ++k) {
                const int index = face.vertex[k];
                const auto found = std::find(local.begin(), local.end(), index);
                triangles[at + 1 + k] = std::distance(local.begin(), found);
                if (found == local.end()) {
                    const auto pos = vertices.size();
                    vertices.resize(pos + 10);
                    for (int axis = 0; axis < 3; ++axis)
                        put16(vertices, pos + 2 * axis, points[index][axis]);
                    for (int c = 0; c < 4; ++c)
                        vertices[pos + 6 + c] = mesh.vertices[index].color >> (8 * c);
                    local.push_back(index);
                }
                put16(triangles, at + 4 + 4 * k, u[k]);
                put16(triangles, at + 6 + 4 * k, v[k]);
            }
            ++i;
        }
        if (start.sign >= 0) {
            for (auto tag : {race_sign::tagA, race_sign::tagB}) {
                auto pos = vertices.size();
                vertices.resize(pos + 10);
                for (unsigned axis = 0; axis < 3; ++axis)
                    put16(vertices, pos + 2 * axis, start.pivot[axis]);
                put32(vertices, pos + 6, tag);
            }
        }
    }
    const auto h = seg.header;
    put16(blob, h + 0x1c, vertices.size() / 10);
    put16(blob, h + 0x1e, triangles.size() / 16);
    put16(blob, h + 0x20, batches.size() / 12);
    blob[h + 0x40] = opaque;
    batch(255, 0);
    auto append = [&](std::size_t field, const Bytes& section) {
        const auto at = reserve_block(blob, section.size());
        put32(blob, h + field, at);
        std::copy(section.begin(), section.end(), blob.begin() + at);
    };
    append(0xc, batches);
    append(4, triangles);
    append(0, vertices);
}

Bytes tile_buffer(int width, int height, bool cutout) {
    Bytes texture(32 + 2 * width * height);
    texture[0] = width;
    texture[1] = height;
    texture[2] = cutout ? 1 : 0x11;
    texture[5] = 1;
    texture[18] = 1;
    put16(texture, 22, texture.size());
    return texture;
}

std::uint16_t rgba16(std::uint32_t rgba) {
    return ((rgba & 0xf8) << 8) | ((rgba >> 5) & 0x7c0) | ((rgba >> 18) & 62) | (rgba >> 31);
}

// The editor paints a 32x32 preview. A mesh-only edit must not reduce a
// 64x32 texture to this preview or change its HD lookup key. Compare in the
// game's colour space at the same pixel centres as import.cpp. Accept only
// ordinary single-frame RGBA16, with no extra flags or asset references.
bool supported_tile(const Bytes& source) {
    if (source.size() < 32 || source.size() > 4128)
        return false;
    const int w = source[0], h = source[1];
    auto size = [](int n) { return n == 8 || n == 16 || n == 32 || n == 64; };
    if (!size(w) || !size(h) || source.size() != std::size_t(32 + 2 * w * h))
        return false;
    const auto expected = tile_buffer(w, h, source[2] == 1);
    return std::equal(expected.begin(), expected.begin() + 32, source.begin());
}

bool matches_tile(const Tile& tile) {
    const auto& source = tile.sourceTexture;
    if (!supported_tile(source))
        return false;
    const int w = source[0], h = source[1];
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const auto index = ((2 * y + 1) * h / 64) * w + (2 * x + 1) * w / 64;
            if (rgba16(tile.pixels[32 * y + x]) != source[32 + 2 * index] * 256 + source[33 + 2 * index])
                return false;
        }
    return true;
}

Bytes tile_payload(const Tile& tile) {
    if (matches_tile(tile))
        return tile.sourceTexture;
    auto texture = tile_buffer(32, 32, false);
    for (std::size_t i = 0; i < tile.pixels.size(); ++i) {
        auto pixel = rgba16(tile.pixels[i]);
        if (!(pixel & 1))
            texture[2] = 1;
        put16(texture, 32 + 2 * i, pixel);
    }
    return texture;
}

// Project the course into the same 60-unit span used for HUD dots. IA8
// minimap rows use N64 interleaving, unlike the RGB road textures.
void minimap(Package& pack, Bytes& model, const Box& box, const std::vector<Point>& line) {
    const auto width = box[3] - box[0], depth = box[5] - box[2];
    require(width > 0 && depth > 0, "The course needs width and depth.");
    const double pixels = 58.0 / std::max(width, depth);
    const int ox = std::lround(32.0 - width * pixels * .5 + 16.5);
    const int oy = std::lround(depth * pixels * .5 - 32.0 - 3.25);
    put32(model, 0x20, 0x7000);
    for (auto pos : {0x28, 0x2c})
        put32(model, pos, std::bit_cast<std::uint32_t>(static_cast<float>(pixels * depth / 60)));
    put16(model, 0x30, ox);
    put16(model, 0x32, oy);
    put16(model, 0x34, 79 - ox);
    put16(model, 0x36, oy);
    put32(model, 0x38, 0xffffff);
    Bytes picture(32 + 4096);
    picture[0] = picture[1] = 64;
    picture[2] = 5;
    picture[3] = 15;
    picture[4] = 2;
    picture[5] = 1;
    put16(picture, 6, 0x4d0);
    picture[18] = 1;
    put16(picture, 22, picture.size());
    auto u = [&](auto p) { return (p.x - box[0]) * pixels + ox - 16.5; };
    auto v = [&](auto p) { return (p.z - box[2]) * pixels - oy - 3.25; };
    for (std::size_t i = 0; i < line.size(); ++i) {
        const auto a = line[i].pos, b = line[(i + 1) % line.size()].pos;
        const double x = u(a), y = v(a), dx = u(b) - x, dy = v(b) - y;
        const double r = std::clamp(line[i].width * pixels * .5, 1.6, 4.0);
        for (int j = 0; j < 64; ++j)
            for (int k = 0; k < 64; ++k) {
                const double tx = k + .5 - x, ty = j + .5 - y;
                const double t = std::clamp((tx * dx + ty * dy) / std::max(.0001, dx * dx + dy * dy), 0., 1.);
                const double distance = std::hypot(tx - t * dx, ty - t * dy);
                if (distance >= r + .5)
                    continue;
                auto& texel = picture[32 + j * 64 + (k ^ (j % 2 ? 4 : 0))];
                texel = std::max(texel,
                                 static_cast<std::uint8_t>(240 + std::lround(15 * std::min(1.0, r + .5 - distance))));
            }
    }
    pack.add("TEXTURES_2D", "minimap/texture.bin", std::move(picture));
    pack.add("SPRITES", "minimap/sprite.bin", {0x70, 0, 0, 1, 0, 77, 0, 66, 0, 0, 0, 0, 0, 1, 0, 0});
}

void model_payload(Package& pack, const Project& project, const std::vector<int>& sprites,
                   const std::vector<int>& signs, const std::vector<Position>& pivots) {
    const auto& mesh = project.mesh;
    require(!mesh.faces.empty() && mesh.faces.size() <= 24576, "Build a mesh with 1 to 24576 triangles.");
    require(!project.tiles.empty() && project.tiles.size() <= 255, "Choose at least one texture tile.");
    std::vector<Bytes> artwork;
    for (const auto& tile : project.tiles) {
        const auto index = artwork.size();
        if (index < sprites.size() && sprites[index] >= 0) {
            auto fallback = tile_buffer(32, 32, true);
            std::fill(fallback.begin() + 32, fallback.end(), 255);
            constexpr std::string_view mark = "TL-SPRITE-01";
            std::copy(mark.begin(), mark.end(), fallback.begin() + 32);
            put16(fallback, 44, sprites[index]);
            artwork.push_back(std::move(fallback));
        } else
            artwork.push_back(tile_payload(tile));
    }
    std::vector<Position> points;
    for (const auto& vertex : mesh.vertices)
        points.push_back(quantize(vertex.pos));
    std::vector<Position> used;
    std::vector<Triangle> faces;
    std::vector<std::pair<int, int>> textures;
    std::size_t solids = 0;
    for (const auto& f : mesh.faces) {
        for (int index : {f.a, f.b, f.c}) {
            require(index >= 0 && static_cast<std::size_t>(index) < points.size(),
                    "A face refers to a missing vertex.");
            used.push_back(points[index]);
        }
        require(f.material >= 0 && static_cast<std::size_t>(f.material) < project.tiles.size(),
                "A face needs a valid material.");
        require((f.surface >= 0 && f.surface <= 18) || f.surface == 255, "A face has an unknown driving surface.");
        const auto key = std::pair{f.material, f.surface};
        const auto found = std::find(textures.begin(), textures.end(), key);
        const int id = std::distance(textures.begin(), found);
        if (found == textures.end())
            textures.push_back(key);
        const auto& tile = artwork[f.material];
        // Older tracks also use surface 17 on a visible wall in front of
        // its invisible collision backing. The editor's high marker keeps
        // those faces distinct. Only game flags are written to the batch.
        const bool invisible = f.surface == 17 && !(f.renderFlags & 0x10000);
        int flags = f.surface == 255 ? 0x200 : invisible ? 0x100 : 0;
        flags |= f.renderFlags & 0x4010;
        if (tile[2] == 1)
            flags |= 0x10;
        if (!(flags & 0x200))
            ++solids;
        faces.push_back({{f.a, f.b, f.c},
                         normal(points[f.a], points[f.b], points[f.c]),
                         id,
                         flags,
                         tile[0],
                         tile[1],
                         triangle_flags(f, effective_sides(f, project.tiles, project.textureSides))});
        if (!signs.empty()) {
            auto& face = faces.back();
            face.sign = signs[faces.size() - 1];
            if (face.sign >= 0)
                face.pivot = pivots[face.sign];
        }
    }
    require(textures.size() <= 255, "Reduce the number of distinct texture and surface combinations below 256.");
    require(solids > 0, "Set at least one road surface to solid.");
    std::vector<Segment> segments;
    const int groups = static_cast<int>(std::clamp<std::size_t>((faces.size() + 63) / 64, 1, 127));
    partition(segments, std::move(faces), points, groups);
    Bytes blob(textureTable);
    put32(blob, 0, reserve_block(blob, 8 * textures.size()));
    for (std::size_t i = 0; i < textures.size(); ++i) {
        auto [tile, surface] = textures[i];
        const auto at = textureTable + i * 8;
        put32(blob, at, 0x7000 + tile);
        blob[at + 4] = artwork[tile][0];
        blob[at + 5] = artwork[tile][1];
        blob[at + 6] = 1;
        blob[at + 7] = surface;
    }
    const auto count = segments.size();
    const auto headers = reserve_block(blob, count * segmentSize);
    put32(blob, 4, headers);
    put16(blob, 0x18, textures.size());
    put16(blob, 0x1a, count);
    put16(blob, 0x1c, 1);
    put16(blob, 0x26, 9);
    for (const auto& seg : segments) {
        used.push_back({seg.box[0], seg.box[1], seg.box[2]});
        used.push_back({seg.box[3], seg.box[4], seg.box[5]});
    }
    const auto box = bounds(used);
    for (int i = 0; i < 3; ++i) {
        put16(blob, 0x3c + 4 * i, box[i]);
        put16(blob, 0x3e + 4 * i, box[i + 3]);
    }
    std::size_t scratch = solids * 64;
    for (std::size_t i = 0; i < count; ++i) {
        auto& seg = segments[i];
        seg.header = headers + i * segmentSize;
        write_geometry(blob, seg, mesh, points);
        scratch += align16(seg.faces.size() * 2);
    }
    const auto boxes = reserve_block(blob, count * 12);
    put32(blob, 8, boxes);
    for (std::size_t i = 0; i < count; ++i)
        for (int j = 0; j < 6; ++j)
            put16(blob, boxes + 12 * i + 2 * j, segments[i].box[j]);
    const auto tree = reserve_block(blob, count * 8);
    put32(blob, 0x14, tree);
    int next = 0;
    write_tree(blob, segments, tree, next, 0, static_cast<int>(count));
    put32(blob, tree + (count - 1) * 8, 0xffffffffu);
    const auto visibility = reserve_block(blob, count * ((count + 7) / 8));
    put32(blob, 0x10, visibility);
    std::fill(blob.begin() + visibility, blob.end(), 255);
    put32(blob, 0xc, blob.size());
    for (const auto& segment : segments)
        write_facets(blob, segment, points);
    put32(blob, 0x48, blob.size());
    require(blob.size() <= 0x100000 && blob.size() + scratch <= 0x800000,
            "This model could exceed the collision memory budget. Simplify the mesh.");
    for (std::size_t i = 0; i < artwork.size(); ++i)
        pack.add("TEXTURES_3D", "textures/" + std::to_string(i) + ".bin", std::move(artwork[i]));
    minimap(pack, blob, box, project.samples);
    pack.add("LEVEL_MODELS", "model.bin", packed(blob, textureTable + 8 * textures.size()));
}

Bytes level_header(const Project& project, int song) {
    // Explicit blank-course defaults. Header references at 34, 36 and BA are
    // left zero for the runtime to resolve against the user's loaded package.
    Bytes h(0xc8);
    h[0] = 6; // Custom tracks
    h[3] = 1;
    h[4] = 3;
    h[5] = h[6] = h[7] = 4;
    put32(h, 8, std::bit_cast<std::uint32_t>(5000.f));
    std::fill(h.begin() + 12, h.begin() + 32, 2);
    h[0x20] = h[0x23] = 4;
    h[0x25] = h[0x28] = 6;
    h[0x2a] = 80;
    h[0x2b] = h[0x2c] = h[0x2d] = 50;
    h[0x2e] = h[0x2f] = 20;
    h[0x30] = 100;
    put16(h, 0x38, 65535); // solid sky
    h[0x48] = 12;
    h[0x4b] = project.laps;
    for (const auto& [id, mode] : mode_ids)
        if (project.mode == mode)
            h[0x4c] = id;
    h[0x4d] = project.defaultVehicle;
    h[0x4e] = project.vehicles;
    h[0x52] = song;
    h[0x53] = 32;
    put16(h, 0x54, 65535);
    h[0x56] = 4;
    h[0x57] = 16;
    h[0x58] = 1;
    h[0x5a] = 6;
    h[0x5c] = 2;
    h[0x5e] = 3;
    h[0x61] = 120;
    h[0x62] = 1;
    h[0x65] = 153;
    h[0x66] = 4;
    std::fill(h.begin() + 0x6a, h.begin() + 0x6e, 1);
    h[0x6f] = 5;
    h[0x70] = 1;
    h[0x71] = 1;
    put16(h, 0x72, 44832);
    std::fill(h.begin() + 0x74, h.begin() + 0x90, 255);
    h[0x9c] = 60;
    h[0xa0] = h[0xa1] = 1;
    put32(h, 0xa4, 0xffffffffu);
    put32(h, 0xac, 0xffffffffu);
    h[0xb0] = 14;
    h[0xb1] = 16;
    h[0xb3] = 18;
    h[0xb7] = h[0xb9] = 1;
    if (project.mode == "boss")
        h[0xb8] = project.boss;
    const std::array<std::uint32_t, 4> skies{0x58a8dc, 0xc65a67, 0x40597e, 0x299c9a};
    const auto sky = skies[static_cast<unsigned>(project.theme) % skies.size()];
    for (const int base : {0x9d, 0xbe, 0xc1})
        for (int i = 0; i < 3; ++i)
            h[base + i] =
                project.sourceHeader.size() == h.size() ? project.sourceHeader[base + i] : sky >> (16 - i * 8);
    return h;
}

struct ObjectMap {
    Bytes data = Bytes(16);
    std::size_t add(int id, int size, Vec3 pos) {
        const auto p = quantize(pos);
        const auto at = data.size();
        data.resize(at + size);
        data[at] = id;
        data[at + 1] = size;
        for (int i = 0; i < 3; ++i)
            put16(data, at + 2 + 2 * i, p[i]);
        return at;
    }
    Bytes finish() {
        put32(data, 0, data.size() - 16);
        data.resize((data.size() + 7) & ~std::size_t(7));
        return packed(data);
    }
};

int angle_byte(double yaw) {
    require(std::isfinite(yaw), "An object has an invalid heading.");
    return static_cast<int>(std::lround(std::remainder(yaw, 360.) * 64. / 360.)) & 63;
}
double heading(Vec3 a, Vec3 b) {
    return std::atan2(double(a.x) - b.x, double(a.z) - b.z) / degrees;
}
Vec3 offset(Vec3 p, double yaw, double lateral, double behind, float lift) {
    return {static_cast<float>(p.x + lateral * std::cos(yaw * degrees) + behind * std::sin(yaw * degrees)), p.y + lift,
            static_cast<float>(p.z - lateral * std::sin(yaw * degrees) + behind * std::cos(yaw * degrees))};
}
std::vector<Object> objects_of(const Project& project, const std::string& type) {
    std::vector<Object> out;
    for (const auto& o : project.objects)
        if (o.type == type)
            out.push_back(o);
    return out;
}

void add_starts(ObjectMap& structure, const Project& project) {
    const auto& line = project.samples;
    const auto n = line.size();
    const int count = start_slots(project);
    // One grid is shared by every allowed vehicle. Only a plane-only course
    // can start high above the road without dropping ground racers onto it.
    const bool planesOnly = project.vehicles == 4;
    auto starts = objects_of(project, "start");
    require(starts.empty() || static_cast<int>(starts.size()) == count,
            "Place every racer start or remove all starts for an automatic grid.");
    std::sort(starts.begin(), starts.end(), [](const auto& a, const auto& b) { return a.value < b.value; });
    for (int i = 0; i < count; ++i) {
        Vec3 p{};
        double yaw = 0;
        if (!starts.empty()) {
            require(starts[i].value == i, "Give each starting position a different player slot, beginning with zero.");
            p = starts[i].pos;
            yaw = starts[i].yaw;
        } else if (!uses_gates(project)) {
            const auto k = n * i / count;
            p = line[k].pos;
            p.y += planesOnly ? 150 : 12;
            yaw = heading(line[k].pos, line[(k + 1) % n].pos);
        } else {
            // Place rows on the actual approach to the finish, not a tangent
            // extrapolated through the first corner.
            bool found = false;
            double distance = 90 + (i / 2) * 115;
            for (std::size_t j = 0; j < n; ++j) {
                const auto& a = line[(n - j) % n];
                const auto& b = line[n - j - 1];
                const double d = std::hypot(b.pos.x - a.pos.x, b.pos.z - a.pos.z);
                if (d >= distance) {
                    const auto t = distance / d;
                    yaw = heading(b.pos, a.pos);
                    const auto lateral = std::min(85., std::min(a.width, b.width) * .17) * (i % 2 ? 1 : -1);
                    const auto y =
                        (b.pos.y - a.pos.y) * t - lateral * std::sin((a.bank + (b.bank - a.bank) * t) * degrees);
                    p = offset(a.pos, yaw, lateral, distance, static_cast<float>(y + (planesOnly ? 150 : 15)));
                    found = true;
                    break;
                }
                distance -= d;
            }
            require(found && std::isfinite(p.y), "Lengthen the starting straight.");
        }
        const auto at = structure.add(20, 12, p);
        structure.data[at + 8] = i;
        structure.data[at + 10] = angle_byte(yaw);
        structure.data[at + 11] = 255;
    }
}

// Vertical loops use a pair of mode triggers and a directed AI spline. Their
// top and bottom project onto the same checkpoint plane. Keep normal gates
// out of this section, following the loop vehicle's graph instead.
struct Loop {
    std::size_t entry{}, exit{};
    bool enabled{};
};
Loop add_loop(ObjectMap& structure, const Project& project) {
    const auto enter = objects_of(project, "loop_in");
    const auto leave = objects_of(project, "loop_out");
    if (enter.empty() && leave.empty())
        return {};
    require(enter.size() == 1 && leave.size() == 1, "Use one loop entry and one exit in this race.");
    const auto& line = project.samples;
    auto nearest = [&](Vec3 point) {
        auto dist = [&](const Point& p) { return std::hypot(point.x - p.pos.x, point.y - p.pos.y, point.z - p.pos.z); };
        return static_cast<std::size_t>(
            std::min_element(line.begin(), line.end(),
                             [&](const Point& a, const Point& b) { return dist(a) < dist(b); }) -
            line.begin());
    };
    Loop loop{nearest(enter.front().pos), nearest(leave.front().pos), true};
    require(loop.entry > 0 && loop.entry + 3 < loop.exit && loop.exit + 1 < line.size(),
            "Keep the finish outside the loop and put its entry before its exit.");
    for (int i : {0, 1}) {
        const auto& o = i ? leave.front() : enter.front();
        const auto at = structure.add(71, 12, o.pos);
        structure.data[at + 8] = 255;
        const auto yaw = angle_byte(o.yaw);
        structure.data[at + 9] = yaw >= 32 ? yaw - 64 : yaw;
        structure.data[at + 10] = i ? 0 : 4;
    }
    std::vector<Vec3> nodes;
    nodes.push_back(enter.front().pos);
    for (auto i = loop.entry + 1; i < loop.exit; ++i) {
        auto p = line[i].pos;
        const auto& prev = nodes.back();
        p.y += 10;
        if (std::hypot(prev.x - p.x, prev.y - p.y, prev.z - p.z) > 300)
            nodes.push_back(p);
    }
    nodes.push_back(leave.front().pos);
    require(nodes.size() >= 4 && nodes.size() <= 127, "Adjust the loop length to fit 4 to 127 guide nodes.");
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto at = structure.add(27, 16, nodes[i]);
        structure.data[at + 9] = i;
        structure.data[at + 10] = structure.data[at + 11] = 255;
        structure.data[at + 12] = i + 1 < nodes.size() ? i + 1 : 255;
        structure.data[at + 13] = i ? i - 1 : 255;
    }
    return loop;
}

void add_gates(ObjectMap& structure, const Project& project, Json& manifest) {
    const auto manual = objects_of(project, "checkpoint");
    const auto loop = add_loop(structure, project);
    // Alternate nodes share their main checkpoint index and do not add lap progress.
    std::vector<std::pair<int, Point>> alternatives;
    auto line = project.samples;
    size_t cursor = 0;
    for (size_t root = 0; root < project.route.size();) {
        const auto& branch = project.route[root++];
        if (!branch.forkSide)
            continue;
        while (root < project.route.size() && project.route[root].forkSide == branch.forkSide)
            ++root;
        while (cursor < line.size() && !line[cursor].forkSide)
            ++cursor;
        size_t start = cursor;
        while (cursor < line.size() && line[cursor].forkSide == branch.forkSide)
            ++cursor;
        if (branch.bends.empty() || (!branch.branchAI && !branch.dynamicAI))
            continue;
        require(cursor > start && manual.empty() && !loop.enabled && !project.customMesh,
                "Shortcut AI needs automatic gates on a generated road without a loop.");
        if (branch.dynamicAI) {
            require(start > 0 && cursor < line.size(), "Keep the finish outside the shortcut.");
            // Insert extra main gates only when the branch needs more paired stations.
            while (cursor - start - 1 < branch.bends.size()) {
                size_t best = start;
                for (size_t k = start + 1; k < cursor; ++k)
                    if (length(sub(line[k + 1].pos, line[k].pos)) > length(sub(line[best + 1].pos, line[best].pos)))
                        best = k;
                auto mid = line[best];
                mid.pos = scale(add(mid.pos, line[best + 1].pos), .5f);
                line.insert(line.begin() + best + 1, mid);
                ++cursor;
            }
            float mainLength = 0, altLength = 0;
            auto previous = line[start].pos;
            auto station = [&](size_t i) {
                if (i == 0 || i > branch.bends.size())
                    return line[i ? cursor : start];
                const auto& b = branch.bends[i - 1];
                return Point{b.pos, b.width, b.bank, b.surface, b.laneOffset};
            };
            for (size_t k = start + 1; k <= cursor; ++k) {
                mainLength += length(sub(line[k].pos, line[k - 1].pos));
                float f = float(k - start) * (branch.bends.size() + 1) / (cursor - start);
                size_t j = size_t(f);
                auto p = station(j), q = station(j + 1);
                float u = f - j;
                p.pos = add(p.pos, scale(sub(q.pos, p.pos), u));
                p.width = std::lerp(p.width, q.width, u);
                p.bank = std::lerp(p.bank, q.bank, u);
                p.laneOffset = std::lerp(p.laneOffset, q.laneOffset, u);
                altLength += length(sub(p.pos, previous));
                previous = p.pos;
                if (k < cursor)
                    alternatives.emplace_back(int(k), p);
            }
            int advantage = int(std::clamp((mainLength - altLength) * 50 / std::max(1.f, mainLength), -20.f, 20.f));
            manifest["aiRoutes"].push_back(
                Json::array({start + 1, cursor, branch.preference, branch.difficulty, branch.aiVehicles, advantage}));
            continue;
        }
        line.erase(line.begin() + start + 1, line.begin() + cursor);
        cursor = start + 1;
        for (const auto& b : branch.bends) {
            line.insert(line.begin() + cursor, Point{b.pos, b.width, b.bank, b.surface, b.laneOffset});
            ++cursor;
        }
    }
    const auto count = manual.empty() ? line.size() : manual.size();
    require(count >= 4 && count <= 127, "Use 4 to 127 checkpoints in driving order.");
    require(count + alternatives.size() <= 127,
            "Main and shortcut gates exceed 127. Reduce road samples or shortcut bends.");
    int index = 0;
    for (std::size_t row = 0; row < count + alternatives.size(); ++row) {
        const bool alt = row >= count;
        const auto i = alt ? size_t(alternatives[row - count].first) : row;
        if (loop.enabled && manual.empty() && i >= loop.entry && i <= loop.exit)
            continue;
        const auto& point = alt ? alternatives[row - count].second : line[i * line.size() / count];
        const auto n = line.size();
        auto pos = point.pos;
        double yaw = heading(line[(i + n - 1) % n].pos, line[(i + 1) % n].pos);
        if (alt) {
            size_t j = row - count;
            auto before =
                j && alternatives[j - 1].first == int(i) - 1 ? alternatives[j - 1].second.pos : line[i - 1].pos;
            auto after = j + 1 < alternatives.size() && alternatives[j + 1].first == int(i) + 1
                             ? alternatives[j + 1].second.pos
                             : line[i + 1].pos;
            yaw = heading(before, after);
        }
        const auto width = std::clamp(point.width, 120.f, 2200.f);
        const auto lane = std::clamp(point.laneOffset, -width * .25f, width * .25f);
        if (manual.empty())
            pos = offset(pos, yaw, lane, 0, static_cast<float>(14 - lane * std::sin(point.bank * degrees)));
        else {
            pos = manual[i].pos;
            yaw = manual[i].yaw;
        }
        const auto at = structure.add(24, 28, pos);
        const int scale = std::clamp(static_cast<int>(std::lround(width / 8)), 48, 180);
        structure.data[at + 8] = scale;
        structure.data[at + 9] = alt ? int(i) : index++;
        structure.data[at + 23] = alt ? 1 : 0;
        structure.data[at + 10] = angle_byte(yaw);
        for (int k = 0; k < 4; ++k) {
            const auto lateral = (k - 1.5) * std::min(.155f * width, (width * .45f - std::abs(lane)) * .6f);
            const auto x = std::clamp(std::lround(lateral * 32. / scale), -120L, 120L);
            structure.data[at + 11 + k] = static_cast<std::uint8_t>(x);
            structure.data[at + 15 + k] = static_cast<std::uint8_t>(std::lround(-x * std::sin(point.bank * degrees)));
        }
        if (loop.enabled && i + 4 >= loop.entry && i <= loop.exit + 3)
            std::fill_n(structure.data.begin() + at + 19, 4, 5);
        structure.data[at + 24] = 255;
    }
}

void add_arena_graph(ObjectMap& structure, const Project& project) {
    auto nodes = arena_route(project);
    const int count = static_cast<int>(nodes.size());
    require(count >= 4 && count <= 127, "Use 4 to 127 arena nodes.");
    if (project.mode == "bananas") {
        // Moving a chest after import must clear its old destination.
        for (auto& node : nodes)
            if (node.value >= 4)
                node.value = 0;
    }
    for (const auto& o : project.objects) {
        if (o.type != "balloon")
            continue;
        auto dist = [&](const Object& node) {
            return std::hypot(node.pos.x - o.pos.x, node.pos.y - o.pos.y, node.pos.z - o.pos.z);
        };
        auto near = std::min_element(nodes.begin(), nodes.end(),
                                     [&](const Object& a, const Object& b) { return dist(a) < dist(b); });
        near->value = 1;
    }
    if (project.mode == "bananas") {
        std::array<int, 4> targets;
        const auto error = deposit_nodes(project, targets);
        require(error.empty(), error);
        // A bot carrying two bananas seeks destination class 4 + racer ID.
        // Give these priority over a nearby balloon.
        for (int player = 0; player < 4; ++player)
            nodes[targets[player]].value = 4 + player;
    }
    for (int i = 0; i < count; ++i) {
        const auto at = structure.add(27, 16, nodes[i].pos);
        structure.data[at + 8] = std::clamp(nodes[i].value, 0, 7);
        structure.data[at + 9] = i;
        structure.data[at + 10] = (i + 1) % count;
        structure.data[at + 11] = (i + count - 1) % count;
        structure.data[at + 12] = structure.data[at + 13] = 255;
    }
}

void add_portrait(ObjectMap& structure, const Object& o, float lift) {
    auto visual = o.pos;
    visual.y += lift;
    const auto at = structure.add(96, 16, visual);
    structure.data[at + 11] = o.type == "deposit" ? 30 : 40;
    put16(structure.data, at + 12, angle_byte(o.yaw));
    structure.data[at + 15] = o.value;
}

void add_eggs(ObjectMap& structure, const Project& project) {
    const auto eggs = objects_of(project, "egg");
    const auto nests = objects_of(project, "nest");
    require(!eggs.empty() && nests.size() == 4, "Place an egg source and four nests.");
    for (int k = 5; k <= 9; ++k)
        require(
            std::any_of(project.mesh.faces.begin(), project.mesh.faces.end(), [&](auto f) { return f.surface == k; }),
            "Paint the egg source and each of the four nest surfaces on the mesh.");
    for (const auto& o : eggs)
        structure.add(95, 8, o.pos);
    std::array<bool, 4> used{};
    for (const auto& o : nests) {
        require(o.value >= 0 && o.value <= 3 && !used[o.value], "Assign each nest to a different player.");
        used[o.value] = true;
        for (int kind : {2, 0}) {
            auto target = o.pos;
            // Ground racers must get within 200 units of the approach and
            // 100 of the drop. Keep the flight path for plane-only arenas.
            target.y += egg_target_lift(project.vehicles, kind);
            const auto at = structure.add(228, 10, target);
            structure.data[at + 8] = kind;
            structure.data[at + 9] = o.value;
        }
        add_portrait(structure, o, 4);
    }
}

void object_payloads(Package& pack, const Project& project) {
    if (reuse_maps(project)) {
        auto retain = [&](const Bytes& original, const char* name, const char* slot) {
            const auto adjusted = ground_egg_targets(project, original);
            pack.add("LEVEL_OBJECT_MAPS", name, adjusted.empty() ? original : packed(adjusted), slot);
        };
        retain(project.sourceStructure, "objects_structure.bin", "structure");
        retain(project.sourceCollectables, "objects_collectables.bin", "collectables");
        return;
    }
    ObjectMap structure, collectables;
    add_starts(structure, project);
    if (uses_gates(project))
        add_gates(structure, project, pack.manifest);
    else if (arena_nodes(project))
        add_arena_graph(structure, project);
    else if (project.mode == "eggs")
        add_eggs(structure, project);
    for (const auto& o : project.objects) {
        if (o.type == "banana") {
            // Banana banking needs CoinCreator (respawns), not a finite set
            // of loose bananas. Other modes retain the ordinary pickup.
            collectables.add(project.mode == "bananas" ? 40 : 83, 8, o.pos);
        } else if (o.type == "deposit" && project.mode == "bananas") {
            const auto at = structure.add(41, 10, o.pos);
            structure.data[at + 8] = o.value + 1; // Treasure uses 1..4, portraits and AI use 0..3.
            // The starting camera sweeps straight through a low sign when
            // the player's start and bank share a node. Keep the sign above it.
            add_portrait(structure, o, 360);
        } else if (o.type == "balloon") {
            const auto at = collectables.add(28, 12, o.pos);
            collectables.data[at + 9] = std::clamp(o.value, 0, 4);
            collectables.data[at + 10] = 66;
        } else if (o.type == "zipper") {
            constexpr int zippers[] = {204, 208, 111}; // ground, water, air
            require(o.value >= 0 && o.value < 3, "Choose a ground, water or air zipper.");
            const auto at = structure.add(zippers[o.value], 12, o.pos);
            structure.data[at + 9] = 112;
            structure.data[at + 10] = angle_byte(o.yaw);
            structure.data[at + 11] = o.value == 0 ? 1 : 0;
        } else if (o.type != "start" &&
                   !((o.type == "checkpoint" || o.type == "loop_in" || o.type == "loop_out") && uses_gates(project)) &&
                   !(o.type == "node" && arena_nodes(project)) &&
                   !((o.type == "egg" || o.type == "nest") && project.mode == "eggs")) {
            throw std::runtime_error("Remove or replace this object before export: " + o.type);
        }
    }
    pack.add("LEVEL_OBJECT_MAPS", "objects_structure.bin", structure.finish(), "structure");
    pack.add("LEVEL_OBJECT_MAPS", "objects_collectables.bin", collectables.finish(), "collectables");
}

void add_music(Package& pack, const Project& project, int song) {
    if (project.music.empty())
        return;
    auto bytes = mods::read_file(mods::utf8_path(project.music), 64u * 1024 * 1024);
    auto u16 = [&](std::size_t i) { return std::uint32_t(bytes[i]) | (std::uint32_t(bytes[i + 1]) << 8); };
    auto u32 = [&](std::size_t i) { return u16(i) | (u16(i + 2) << 16); };
    auto is = [&](std::size_t i, const char* tag) { return std::equal(bytes.begin() + i, bytes.begin() + i + 4, tag); };
    require(bytes.size() >= 44 && is(0, "RIFF") && is(8, "WAVE"), "Choose a 16-bit PCM WAV file.");
    std::uint32_t rate = 0, channels = 0, size = 0;
    for (std::size_t i = 12; i + 8 <= bytes.size();) {
        const auto len = u32(i + 4);
        require(len <= bytes.size() - i - 8, "The WAV file ends too soon.");
        if (is(i, "fmt ")) {
            require(len >= 16 && u16(i + 8) == 1 && u16(i + 22) == 16, "Choose uncompressed 16-bit PCM.");
            channels = u16(i + 10);
            rate = u32(i + 12);
            require(channels >= 1 && channels <= 2 && rate >= 8000 && rate <= 192000 && u16(i + 20) == 2 * channels,
                    "Choose mono or stereo at 8 to 192 kHz.");
        }
        if (is(i, "data")) {
            size = len;
            break;
        }
        i += 8 + len + (len % 2);
    }
    require(channels && rate && size && !(size % (2 * channels)), "The WAV file needs complete audio frames.");
    pack.manifest["schemaVersion"] = 2;
    pack.manifest["music"] = {{"file", "music/main.wav"},
                              {"codec", "wav"},
                              {"format", "audio-stream-v1"},
                              {"bytes", bytes.size()},
                              {"sha256", mods::sha256(bytes)},
                              {"sampleRate", rate},
                              {"channels", channels},
                              {"frames", size / (2 * channels)},
                              {"volume", 90},
                              {"carrierSequence", song},
                              {"finalLap", "speedup"},
                              {"loopStartFrame", 0},
                              {"loopEndFrame", 0}};
    // Restore valid playback choices only for the same WAV. File paths, byte
    // counts, hashes, carrier and stream metadata always come from this build.
    auto& songInfo = pack.manifest["music"];
    if (!project.sourceMusic.empty() && project.sourceMusic.size() <= 4096) {
        const auto original = Json::parse(project.sourceMusic, nullptr, false);
        if (original.is_object() && original.contains("sha256") && original.at("sha256") == songInfo["sha256"]) {
            auto number = [&](const char* key, std::uint64_t limit, std::uint64_t fallback) {
                if (original.contains(key) && original.at(key).is_number_unsigned()) {
                    auto n = original.at(key).get<std::uint64_t>();
                    if (n <= limit)
                        return n;
                }
                return fallback;
            };
            const auto frames = size / (2 * channels);
            const auto start = number("loopStartFrame", frames, 0), end = number("loopEndFrame", frames, 0);
            if (start < (end ? end : frames)) {
                songInfo["loopStartFrame"] = start;
                songInfo["loopEndFrame"] = end;
            }
            songInfo["volume"] = number("volume", 200, 90);
            if (original.contains("finalLap") && original.at("finalLap") == "constant")
                songInfo["finalLap"] = "constant";
            if (original.contains("offlineFinalLap") && original.at("offlineFinalLap") == "stretch112")
                songInfo["offlineFinalLap"] = "stretch112";
        }
    }
    pack.files.emplace("music/main.wav", std::move(bytes));
}

struct Archive {
    mz_zip_archive zip{};
    ~Archive() {
        mz_zip_writer_end(&zip);
    }
};
// Replacement lookup uses the Rice name of the original RGBA16
// tile, not a digest of the HD PNG. Each big-endian texel pair is a
// little-endian word in the renderer's byte-swapped RDRAM view.
std::uint32_t word(const Bytes& bytes, std::size_t at) {
    return (std::uint32_t(bytes[at]) << 24) | (std::uint32_t(bytes[at + 1]) << 16) |
           (std::uint32_t(bytes[at + 2]) << 8) | bytes[at + 3];
}
} // namespace
std::string tile_identity(const std::vector<std::uint8_t>& bytes) {
    if (!supported_tile(bytes))
        return {};
    std::uint32_t crc = 0;
    const int stride = bytes[0] * 2;
    const unsigned height = bytes[1];
    for (unsigned row = 0; row < height; ++row) {
        std::uint32_t value = 0;
        for (int x = stride - 4; x >= 0; x -= 4) {
            value = word(bytes, 32 + row * stride + x) ^ x;
            crc = std::rotl(crc, 4) + value;
        }
        crc += value ^ (height - 1 - row);
    }
    std::string id = "00000000#0#2";
    constexpr char digits[] = "0123456789abcdef";
    for (int i = 0; i < 8; ++i)
        id[7 - i] = digits[(crc >> (4 * i)) & 15];
    return id;
}
namespace {

// Imported HD packs stay read-only. Read one matching image from the
// original ZIP, without extracting names or copying unrelated entries.
struct ArtSource {
    std::string path;
    Bytes archive;
    mz_zip_archive reader{};
    ~ArtSource() {
        if (reader.m_pState)
            mz_zip_reader_end(&reader);
    }
    Bytes load(const Tile& tile) {
        const auto source = mods::utf8_path(tile.hdPath);
        if (source.extension() != ".zip")
            return mods::read_file(source, 16 * mods::MiB);
        const auto id = tile_identity(tile.sourceTexture);
        require(!id.empty() && matches_tile(tile),
                "A painted tile still links to the old HD pack. Choose new HD artwork or remove that link.");
        if (path != tile.hdPath) {
            if (reader.m_pState)
                mz_zip_reader_end(&reader);
            reader = {};
            archive = mods::read_file(source, 68 * mods::MiB);
            require(mz_zip_reader_init_mem(&reader, archive.data(), archive.size(), 0) &&
                        mz_zip_reader_get_num_files(&reader) <= 512,
                    "Choose an intact HD texture ZIP.");
            path = tile.hdPath;
        }
        const auto member = "Diddy Kong Racing#" + id + "_all.png";
        const auto index = mz_zip_reader_locate_file(&reader, member.c_str(), nullptr, MZ_ZIP_FLAG_CASE_SENSITIVE);
        mz_zip_archive_file_stat stat{};
        require(index >= 0 && mz_zip_reader_file_stat(&reader, index, &stat) && stat.m_uncomp_size > 0 &&
                    stat.m_uncomp_size <= 16 * mods::MiB,
                "The linked HD tile is missing or too large. Check the original pack.");
        Bytes file(static_cast<std::size_t>(stat.m_uncomp_size));
        require(mz_zip_reader_extract_to_mem(&reader, index, file.data(), file.size(), 0),
                "Could not read an image from the HD pack.");
        return file;
    }
};

// Retain only image chunks in shared files. A PNG can include comments,
// editor paths and embedded thumbnails that aren't part of the replacement.
// Limit decode work to the same 16 MP budget as the launcher's tile editor.
Bytes hd_image(const Bytes& file, const Bytes& texture, bool linked) {
    constexpr std::array<std::uint8_t, 8> signature{137, 80, 78, 71, 13, 10, 26, 10};
    require(file.size() >= 45 && std::equal(signature.begin(), signature.end(), file.begin()),
            "Choose a PNG file for the HD tile.");
    Bytes clean(signature.begin(), signature.end()), data;
    std::size_t stride = 0, rows = 0;
    bool end = false;
    for (std::size_t at = 8; at + 12 <= file.size();) {
        const auto n = word(file, at);
        require(n <= file.size() - at - 12, "The HD image is truncated.");
        require(word(file, at + 8 + n) == mz_crc32(0, file.data() + at + 4, 4 + n), "The HD image is damaged.");
        const std::string_view tag(reinterpret_cast<const char*>(file.data() + at + 4), 4);
        bool retain = true;
        if (at == 8) {
            require(tag == "IHDR" && n == 13, "The HD image needs a PNG header.");
            const auto width = word(file, 16), height = word(file, 20);
            // Existing packs may deliberately scale each axis by a different
            // factor. Keep their original artwork when relinking by identity.
            require(width >= 32 && width <= 4096 && height >= 32 && height <= 4096 &&
                        (linked || width * texture[1] == height * texture[0]),
                    "Choose a 32 to 4096 pixel PNG with the same shape as the game tile (" +
                        std::to_string(texture[0]) + " x " + std::to_string(texture[1]) + ").");
            require(file[24] == 8 && (file[25] == 2 || file[25] == 6) && file[26] == 0 && file[27] == 0 &&
                        file[28] == 0,
                    "Save the HD image as 8-bit RGB or RGBA PNG without interlacing.");
            stride = width * (file[25] == 6 ? 4 : 3) + 1;
            rows = height;
        } else if (tag == "IDAT") {
            data.insert(data.end(), file.begin() + at + 8, file.begin() + at + 8 + n);
        } else if (tag == "IEND") {
            require(n == 0 && at + 12 == file.size(), "Check the last chunk of the HD PNG.");
            end = true;
        } else {
            require(tag == "PLTE" || (file[at + 4] & 32), "Unsupported PNG format.");
            retain = tag == "sRGB" || tag == "gAMA" || tag == "tRNS";
        }
        if (retain)
            clean.insert(clean.end(), file.begin() + at, file.begin() + at + 12 + n);
        at += 12 + n;
    }
    require(end && !data.empty() && stride && rows, "The HD PNG is missing image data.");
    Bytes decoded(stride * rows);
    require(tinfl_decompress_mem_to_mem(decoded.data(), decoded.size(), data.data(), data.size(),
                                        TINFL_FLAG_PARSE_ZLIB_HEADER) == decoded.size(),
            "Could not read all pixels from the HD image.");
    for (std::size_t row = 0; row < rows; ++row)
        require(decoded[row * stride] <= 4, "Check the scanlines of the HD PNG.");
    return clean;
}

void pair_hd(Package& pack, const Project& project) {
    if (std::none_of(project.tiles.begin(), project.tiles.end(), [](const Tile& t) { return !t.hdPath.empty(); }))
        return;
    auto base = [&](std::size_t i) -> Bytes& { return pack.files.at("textures/" + std::to_string(i) + ".bin"); };
    std::map<std::string, std::size_t> used;
    for (std::size_t i = 0; i < project.tiles.size(); ++i)
        if (project.tiles[i].hdPath.empty())
            used.emplace(tile_identity(base(i)), i);
    Archive writer;
    require(mz_zip_writer_init_heap(&writer.zip, 0, 0), "Could not start the HD archive.");
    Json entries = Json::array();
    ArtSource source;
    std::size_t total = 0;
    for (std::size_t i = 0; i < project.tiles.size(); ++i) {
        const auto& path = project.tiles[i].hdPath;
        if (path.empty())
            continue;
        auto& texture = base(i);
        auto id = tile_identity(texture);
        // Two identical game tiles can legitimately have different HD art.
        // Give the second one a distinct lookup key by nudging a single low
        // blue bit, retaining the alpha bit and every other channel.
        for (std::size_t at = 35; used.count(id) && at < texture.size(); at += 4) {
            texture[at] ^= 2;
            id = tile_identity(texture);
            if (used.count(id))
                texture[at] ^= 2;
        }
        require(used.emplace(id, i).second, "Two tiles need different artwork. Change one base tile.");
        // Imported OBJ UVs address the whole image even when its game proxy is square.
        const bool imported = !project.tiles[i].objMaterial.empty() || mods::utf8_path(path).extension() == ".zip";
        auto png = hd_image(source.load(project.tiles[i]), texture, imported);
        total += png.size();
        require(total <= 64 * mods::MiB, "Reduce the combined HD artwork to 64 MiB or less.");
        auto member = "Diddy Kong Racing#" + id + "_all.png";
        require(mz_zip_writer_add_mem(&writer.zip, member.c_str(), png.data(), png.size(), MZ_NO_COMPRESSION),
                "Could not add the HD tile to the pack.");
        entries.push_back({{"ordinal", i}, {"name", "Tile " + std::to_string(i + 1)}, {"identity", id}});
    }

    // Match rice_pack.texture_digest in exporter order, including each base
    // tile exactly once. The minimap is not part of this HD pack.
    Bytes payload;
    for (std::size_t i = 0; i < project.tiles.size(); ++i) {
        const auto& tile = base(i);
        const auto at = payload.size();
        payload.resize(at + 4);
        put32(payload, at, tile.size());
        payload.insert(payload.end(), tile.begin(), tile.end());
    }
    const auto digest = mods::sha256(payload).substr(0, 16);
    const auto stamp =
        Json{{"schemaVersion", 1}, {"track", project.id}, {"textureDigest", digest}, {"textures", entries}}.dump(2);
    require(mz_zip_writer_add_mem(&writer.zip, "dkr-r-track.json", stamp.data(), stamp.size(), MZ_DEFAULT_COMPRESSION),
            "Could not label the HD archive.");
    void* output = nullptr;
    std::size_t length = 0;
    require(mz_zip_writer_finalize_heap_archive(&writer.zip, &output, &length), "Could not finish the HD ZIP.");
    std::unique_ptr<void, decltype(&mz_free)> owned(output, mz_free);
    const auto bytes = static_cast<const std::uint8_t*>(output);
    pack.hd.assign(bytes, bytes + length);
    pack.manifest["hdTexturePack"] = {{"file", project.id + "-hd.zip"}, {"textureDigest", digest}};
}

void write_file(const fs::path& path, const void* data, std::size_t size) {
    fs::create_directories(path.parent_path());
    std::ofstream stream(path, std::ios::binary);
    stream.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    stream.close();
    require(static_cast<bool>(stream), "Could not write the export. Check the destination and free space.");
}

// A unique export folder keeps running tests and requests pinned to their
// exact versions. The watched folder sees the .dkrmap only after the ZIP and
// every entry are complete. Existing user packages are never overwritten.
void publish_pair(const Package& pack, const fs::path& root, const std::string& id,
                  const included::ExportContext* codes) {
    require(!root.empty(), "Choose an export folder.");
    fs::create_directories(root);
    const auto folder = root / (id + ".dkrmap"), archive = root / (id + ".zip"),
               stage = root / ("." + id + ".building");
    const auto hd_name = id + "-hd.zip";
    const auto hd_path = root / hd_name;
    require(!fs::exists(folder) && !fs::exists(archive) && !fs::exists(hd_path),
            "This version exists. Choose a fresh export folder.");
    require(fs::create_directory(stage), "Another build is present. Choose a fresh export folder.");
    bool written = false, hd_written = false;
    try {
        Archive writer;
        require(mz_zip_writer_init_heap(&writer.zip, 0, 0), "Could not start the ZIP.");
        for (const auto& [name, data] : pack.files) {
            if (!codes)
                write_file(stage / "course" / name, data.data(), data.size());
            const auto member = id + ".dkrmap/" + name;
            require(
                mz_zip_writer_add_mem(&writer.zip, member.c_str(), data.data(), data.size(), MZ_DEFAULT_COMPRESSION),
                "Could not add " + name + " to the ZIP.");
        }
        if (!pack.hd.empty()) {
            if (!codes)
                write_file(stage / "hd", pack.hd.data(), pack.hd.size());
            require(
                mz_zip_writer_add_mem(&writer.zip, hd_name.c_str(), pack.hd.data(), pack.hd.size(), MZ_NO_COMPRESSION),
                "Could not include the matching HD pack.");
        }
        void* output = nullptr;
        std::size_t length = 0;
        require(mz_zip_writer_finalize_heap_archive(&writer.zip, &output, &length), "Could not finish the ZIP.");
        std::unique_ptr<void, decltype(&mz_free)> owned(output, mz_free);
        if (codes) {
            const mods::View zipBytes(static_cast<const std::uint8_t*>(output), length);
            auto review =
                runtime::custom_tracks::inspect_included_archive(zipBytes, codes->version, "us.v80", codes->modules);
            require(review.id == id && review.requires_review(), "Code inventory readback failed.");
            write_file(stage / "package", output, length);
            fs::rename(stage / "package", archive);
            fs::remove(stage);
            return;
        }
        write_file(stage / "package", output, length);
        if (!pack.hd.empty()) {
            fs::rename(stage / "hd", hd_path);
            hd_written = true;
        }
        fs::rename(stage / "package", archive);
        written = true;
        fs::rename(stage / "course", folder);
    } catch (...) {
        std::error_code ec;
        if (written)
            fs::remove(archive, ec);
        if (hd_written)
            fs::remove(hd_path, ec);
        fs::remove_all(stage, ec);
        throw;
    }
    std::error_code ec;
    fs::remove(stage, ec);
}
} // namespace

bool export_track(const Project& input, const std::filesystem::path& folder, std::string& error,
                  const included::ExportContext* codes) {
    error.clear();
    try {
        std::vector<int> sprites, signs;
        std::vector<Position> pivots;
        std::optional<Project> baked;
        if (!input.instances.empty()) {
            auto& compiled = baked.emplace(input);
            prepare_race_sprites(compiled, &sprites);
            compiled.mesh = scene_mesh(compiled);
            bind_prop_colours(compiled, input.mesh.faces.size());
            signs.resize(input.mesh.faces.size(), -1);
            for (const auto& item : input.instances) {
                const auto& model = *find_prop(input, item.model);
                signs.insert(signs.end(), model.mesh.faces.size(), model.billboard ? int(pivots.size()) : -1);
                if (model.billboard)
                    pivots.push_back(quantize(item.pos));
            }
            compiled.instances.clear();
            compiled.models.clear();
        }
        const Project& project = baked ? *baked : input;
        const auto& id = project.id;
        require(valid_slug(id), "Use a short track ID with lowercase letters, numbers or dashes.");
        require(!project.name.empty() && project.name.size() <= 160, "Give this track a short name.");
        require(valid_mode(project.mode), "Choose a supported game mode.");
        require(valid_vehicles(project), "Allow at least one vehicle and choose a default from that list.");
        require(project.samples.size() >= 4 && project.samples.size() <= 4096,
                "Make a closed route with at least four samples.");
        require(project.laps >= 1 && project.laps <= 5, "Choose 1 to 5 laps.");
        require(project.musicId >= 0 && project.musicId < 66, "Choose a song from the game's music list.");
        require(project.objects.size() <= 512, "Reduce the number of objects to 512 or fewer.");
        // The stock egg AI retries its target search until it finds either a
        // free egg or a weapon balloon. Without a fallback it can stall a race.
        if (project.mode == "eggs")
            require(!objects_of(project, "balloon").empty(),
                    "Add a weapon balloon so egg racers have a fallback target.");
        for (const auto& p : project.samples) {
            quantize(p.pos);
            require(std::isfinite(p.bank) && std::isfinite(p.laneOffset) && std::isfinite(p.width) && p.width > 0,
                    "Check the route width and banking.");
        }
        for (const auto& o : project.objects)
            quantize(o.pos);
        Package pack;
        pack.manifest = {{"schemaVersion", 1}, {"id", id}, {"name", project.name}, {"adds", Json::array()}};
        if (!project.author.empty())
            pack.manifest["author"] = project.author;
        if (!project.description.empty())
            pack.manifest["description"] = project.description;
        const int song = !project.music.empty() && !project.musicId ? 37 : project.musicId;
        pack.add("LEVEL_HEADERS", "header.bin", level_header(project, song));
        model_payload(pack, project, sprites, signs, pivots);
        pair_hd(pack, project);
        object_payloads(pack, project);
        add_music(pack, project, song);
        require(bool(codes) == !project.includedCodes.empty(),
                "Use the private Included Magic Codes export for this project.");
        if (codes)
            included::embed(project, *codes, pack.manifest, pack.files);
        const auto text = pack.manifest.dump(2);
        pack.files.emplace("manifest.json", Bytes(text.begin(), text.end()));
        publish_pair(pack, folder, id, codes);
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}
} // namespace dkr::track_lab
