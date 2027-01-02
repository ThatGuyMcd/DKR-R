#pragma once
#include "workshop.hpp"
#include <miniz/miniz.h>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <map>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace dkr::track_lab::obj_scene {
namespace fs = std::filesystem;
using Bytes = std::vector<unsigned char>;
constexpr size_t mb = 1024 * 1024;
inline void check(bool ok, const std::string& why) {
    if (!ok)
        throw std::runtime_error(why);
}
inline std::string name(const fs::path& path) {
    auto s = path.generic_u8string();
    return {s.begin(), s.end()};
}
inline std::string trim(std::string s) {
    auto i = s.find_first_not_of(" \t\r\n");
    if (i == s.npos)
        return {};
    s = s.substr(i, s.find_last_not_of(" \t\r\n") - i + 1);
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"')
        return s.substr(1, s.size() - 2);
    return s;
}
inline std::string lower(std::string s) {
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return s;
}
inline std::string relative_file(const std::string& from, std::string ref) {
    std::replace(ref.begin(), ref.end(), '\\', '/');
    check(!ref.empty() && ref.size() <= 1024 && ref.front() != '/' && ref.find(':') == ref.npos &&
              ref.find('\0') == ref.npos,
          "Use relative paths inside the scene folder: " + ref);
    auto p = (fs::u8path(from).parent_path() / fs::u8path(ref)).lexically_normal();
    for (const auto& component : p)
        check(component != ".." && component != "." && !component.empty() && name(component).back() != '.' &&
                  name(component).back() != ' ',
              "File outside scene folder: " + ref);
    return name(p);
}

// ZIP members stay in memory. A loose model can only reference regular files
// inside its own directory, with no links in the relative path.
class Source {
    fs::path root;
    Bytes archive;
    mz_zip_archive zip{};
    std::map<std::string, unsigned> members;
    size_t budget = 160 * mb;

    Bytes disk(const fs::path& path, size_t limit) {
        check(fs::is_regular_file(fs::symlink_status(path)), "Missing scene file: " + name(path.filename()));
        const auto size = fs::file_size(path);
        check(size && size <= limit, "Empty or oversized scene file: " + name(path.filename()));
        Bytes bytes(static_cast<size_t>(size));
        std::ifstream file(path, std::ios::binary);
        check(bool(file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())), "Could not read scene file.");
        return bytes;
    }

  public:
    Source() = default;
    Source(const Source&) = delete;
    Source& operator=(const Source&) = delete;
    ~Source() {
        if (zip.m_pState)
            mz_zip_reader_end(&zip);
    }
    std::string open(const fs::path& path) {
        root = fs::canonical(path.parent_path());
        if (lower(name(path.extension())) != ".zip")
            return relative_file("", name(path.filename()));
        archive = disk(path, 128 * mb);
        check(mz_zip_reader_init_mem(&zip, archive.data(), archive.size(), 0) &&
                  mz_zip_reader_get_num_files(&zip) <= 2048,
              "Invalid scene ZIP or too many files.");
        std::string obj;
        for (unsigned i = 0; i < mz_zip_reader_get_num_files(&zip); ++i) {
            if (mz_zip_reader_is_file_a_directory(&zip, i))
                continue;
            mz_zip_archive_file_stat stat{};
            check(mz_zip_reader_file_stat(&zip, i, &stat) && !stat.m_is_encrypted &&
                      mz_zip_reader_get_filename(&zip, i, nullptr, 0) == std::string(stat.m_filename).size() + 1,
                  "Invalid or encrypted scene member.");
            auto file = relative_file("", stat.m_filename);
            check(members.emplace(file, i).second, "Duplicate scene file: " + file);
            if (lower(file).ends_with(".obj") && !file.starts_with("__MACOSX/")) {
                check(obj.empty(), "Keep only one OBJ per scene ZIP.");
                obj = file;
            }
        }
        check(!obj.empty(), "No OBJ in this ZIP.");
        return obj;
    }
    Bytes read(const std::string& file, size_t limit) {
        limit = std::min(limit, budget);
        Bytes data;
        if (archive.empty()) {
            fs::path path = root;
            for (const auto& part : fs::u8path(file)) {
                path /= part;
                check(!fs::is_symlink(fs::symlink_status(path)), "Linked scene files are not supported.");
            }
            check(fs::is_regular_file(fs::symlink_status(path)) &&
                      fs::canonical(path).lexically_relative(root).generic_string().find("..") != 0,
                  "Missing or out-of-folder file: " + file);
            data = disk(path, limit);
        } else {
            const auto it = members.find(file);
            check(it != members.end(), "Missing scene file: " + file);
            mz_zip_archive_file_stat stat{};
            check(mz_zip_reader_file_stat(&zip, it->second, &stat) && stat.m_uncomp_size && stat.m_uncomp_size <= limit,
                  "Empty or oversized ZIP member: " + file);
            data.resize(size_t(stat.m_uncomp_size));
            check(mz_zip_reader_extract_to_mem(&zip, it->second, data.data(), data.size(), 0),
                  "Damaged ZIP member: " + file);
        }
        budget -= data.size();
        return data;
    }
    template <class F> void lines(const std::string& file, size_t limit, F process) {
        auto data = read(file, limit);
        check(std::find(data.begin(), data.end(), 0) == data.end(), "Expected UTF-8 text in " + file);
        std::istringstream input(std::string(data.begin(), data.end()));
        std::string line;
        int n = 0;
        while (std::getline(input, line)) {
            ++n;
            if (n == 1 && line.starts_with("\xef\xbb\xbf"))
                line.erase(0, 3);
            check(line.size() <= 65536 && n <= 1500000, "Scene text is too large.");
            line = trim(line.substr(0, line.find('#')));
            if (line.empty())
                continue;
            auto split = line.find_first_of(" \t");
            try {
                process(line.substr(0, split), split == line.npos ? std::string{} : trim(line.substr(split)));
            } catch (const std::exception& e) {
                throw std::runtime_error(file + " line " + std::to_string(n) + ": " + e.what());
            }
        }
    }
};
struct Material {
    std::string diffuse, opacity;
    std::array<float, 4> tint{1, 1, 1, 1};
    float sx{1}, sy{1}, dx{}, dy{};
};
struct Scene {
    Project project;
    std::vector<std::string> names;
    std::vector<Bytes> png;
    size_t groups{}, libraries{}, images{}, unsupported{};
    bool route{};
};
inline float number(std::string_view text) {
    std::istringstream stream{std::string(text)};
    stream.imbue(std::locale::classic());
    float v{};
    check(bool(stream >> v) && stream.eof() && std::isfinite(v) && std::abs(v) <= 1e8f, "Invalid number.");
    return v;
}
inline int index(std::string_view s, size_t count) {
    int v = 0;
    auto result = std::from_chars(s.data(), s.data() + s.size(), v);
    check(result.ec == std::errc{} && result.ptr == s.data() + s.size() && v != 0 && v >= -int(count) &&
              v <= int(count),
          "Vertex or texture index out of range.");
    return v > 0 ? v - 1 : int(count) + v;
}
inline std::string token(std::istringstream& line) {
    std::string s;
    check(bool(line >> s), "Missing value.");
    return s;
}
inline void read_materials(Source& files, const std::string& file, std::map<std::string, Material>& materials,
                           Scene& scene) {
    Material* m = nullptr;
    ++scene.libraries;
    check(scene.libraries <= 64, "Too many material libraries.");
    files.lines(file, 4 * mb, [&](std::string key, const std::string& value) {
        std::istringstream line(value);
        key = lower(key);
        if (key == "newmtl") {
            check(materials.size() < 4096 && !value.empty() && value.size() <= 256 && !materials.contains(value),
                  "Missing or duplicate material: " + value);
            m = &materials[value];
        } else if (m) {
            if (key == "kd") {
                for (int i = 0; i < 3; ++i)
                    m->tint[i] = std::clamp(number(token(line)), 0.f, 1.f);
            } else if (key == "d" || key == "tr") {
                float f = std::clamp(number(token(line)), 0.f, 1.f);
                m->tint[3] = key == "d" ? f : 1 - f;
            } else if (key == "map_kd" || key == "map_d") {
                std::string ref = value;
                while (ref.starts_with("-")) {
                    std::istringstream options(ref);
                    auto flag = token(options);
                    if ((flag == "-s" || flag == "-o") && key == "map_kd") {
                        float x = number(token(options)), y = number(token(options));
                        (flag == "-s" ? m->sx : m->dx) = x;
                        (flag == "-s" ? m->sy : m->dy) = y;
                        auto start = options.tellg();
                        auto z = token(options);
                        if (z.find_first_not_of("0123456789+-.") != z.npos) {
                            options.clear();
                            options.seekg(start);
                        }
                    } else if (flag == "-clamp") {
                        if (token(options) != "off")
                            ++scene.unsupported;
                    } else
                        throw std::runtime_error("Unsupported texture option: " + flag);
                    std::getline(options, ref);
                    ref = trim(ref);
                }
                (key == "map_kd" ? m->diffuse : m->opacity) = relative_file(file, trim(ref));
            } else if (key.starts_with("map_") || key == "bump" || key == "norm" || key == "disp" || key == "refl")
                ++scene.unsupported;
        }
    });
}

// Project each polygon onto its dominant plane. Ear clipping retains winding
// and the independent texture coordinates on each face corner.
inline void polygon(Mesh& mesh, std::vector<int> ids, int material) {
    if (ids.size() > 3 && ids.front() == ids.back())
        ids.pop_back();
    check(ids.size() >= 3 && ids.size() <= 256 && mesh.faces.size() + ids.size() - 2 <= 24576,
          "Use 3–256 corners per face and at most 24,576 triangles.");
    auto point = [&](int i) { return mesh.vertices[i].pos; };
    Vec3 normal{};
    for (size_t i = 1; i + 1 < ids.size(); ++i)
        normal = add(normal, cross(sub(point(ids[i]), point(ids[0])), sub(point(ids[i + 1]), point(ids[0]))));
    check(length(normal) > 0, "Face has zero area. Clean the mesh before export.");
    normal = unit(normal);
    auto area = [&](int a, int b, int c) {
        auto d = cross(sub(point(b), point(a)), sub(point(c), point(a)));
        return normal.x * d.x + normal.y * d.y + normal.z * d.z;
    };
    while (ids.size() >= 3) {
        bool clipped = false;
        for (size_t j = 0; j < ids.size(); ++j) {
            int a = ids[(j + ids.size() - 1) % ids.size()], b = ids[j], c = ids[(j + 1) % ids.size()];
            if (area(a, b, c) <= 0)
                continue;
            if (std::any_of(ids.begin(), ids.end(), [&](int x) {
                    return x != a && x != b && x != c && area(a, b, x) >= 0 && area(b, c, x) >= 0 && area(c, a, x) >= 0;
                }))
                continue;
            mesh.faces.push_back({a, b, c, material, 0});
            ids.erase(ids.begin() + j);
            clipped = true;
            break;
        }
        check(clipped, "Cannot triangulate this face. Triangulate it in the source editor.");
    }
}

template <class Paint> Scene load(const fs::path& path, std::string id, float scaleFactor, bool zUp, Paint paint) {
    Source files;
    auto file = files.open(path);
    Scene scene;
    auto& p = scene.project;
    p.id = std::move(id);
    p.name = name(fs::u8path(file).stem());
    check(!p.name.empty() && p.name.size() <= 160, "Use a shorter file name.");
    p.customMesh = true;
    p.rails = false;
    std::map<std::string, Material> materials{{"", {}}};
    std::map<std::string, int> slots;
    std::vector<Vertex> positions;
    std::vector<std::array<float, 2>> uv;
    std::map<std::tuple<int, int, int>, int> remap;
    std::string current;
    size_t normals = 0;
    std::vector<Vec3> linePath;
    files.lines(file, 32 * mb, [&](const std::string& key, const std::string& value) {
        std::istringstream in(value);
        if (key == "mtllib") {
            if (lower(value).find(".mtl ") != std::string::npos) {
                std::string lib;
                while (in >> lib)
                    read_materials(files, relative_file(file, trim(lib)), materials, scene);
            } else
                read_materials(files, relative_file(file, value), materials, scene);
        } else if (key == "usemtl") {
            check(value.size() <= 256, "Material name is too long.");
            current = value;
        } else if (key == "o" || key == "g") {
            ++scene.groups;
        } else if (key == "v") {
            check(positions.size() < 200000, "Limit the OBJ to 200,000 positions.");
            Vec3 v{number(token(in)), number(token(in)), number(token(in))};
            Vertex vertex{zUp ? Vec3{v.x, v.z, -v.y} : v};
            std::string channel;
            std::vector<float> channels;
            while (in >> channel)
                channels.push_back(number(channel));
            if (channels.size() == 3 || channels.size() == 4) {
                vertex.color = 0;
                for (int k = 0; k < 4; ++k) {
                    float f = k < int(channels.size()) ? channels[k] : 1.f;
                    vertex.color |= uint32_t(std::lround(255 * std::clamp(f, 0.f, 1.f))) << (8 * k);
                }
            } else
                check(channels.empty() || (channels.size() == 1 && channels.front() == 1),
                      "Unsupported vertex format.");
            positions.push_back(vertex);
        } else if (key == "vt") {
            check(uv.size() < 400000, "Too many texture coordinates.");
            uv.push_back({number(token(in)), number(token(in))});
        } else if (key == "vn") {
            ++normals;
        } else if (key == "l" && linePath.empty()) {
            std::string s;
            while (in >> s) {
                check(linePath.size() <= 127, "Use at most 127 route points.");
                linePath.push_back(positions[index(s.substr(0, s.find('/')), positions.size())].pos);
            }
            if (linePath.size() > 1 && length(sub(linePath.front(), linePath.back())) == 0)
                linePath.pop_back();
            else
                linePath.clear();
            if (linePath.size() < 4)
                linePath.clear();
        } else if (key == "f") {
            if (!materials.contains(current) && materials.size() == 1 && scene.libraries == 0) {
                auto fallback = fs::u8path(file);
                fallback.replace_extension(".mtl");
                read_materials(files, name(fallback), materials, scene);
            }
            check(materials.contains(current), "Missing material: " + current + ". Check the MTL file.");
            const auto& mat = materials.at(current);
            if (!slots.contains(current)) {
                check(slots.size() < 255, "More than 255 materials in use.");
                slots.emplace(current, int(slots.size()));
                scene.names.push_back(current.empty() ? "Unassigned" : current);
            }
            const int slot = slots.at(current);
            std::vector<int> face;
            std::string corner;
            while (in >> corner) {
                const auto a = corner.find('/');
                const auto b = a == corner.npos ? a : corner.find('/', a + 1);
                const int pos = index(corner.substr(0, a), positions.size());
                int tex = -1;
                if (a != corner.npos && a + 1 < corner.size() && b != a + 1)
                    tex = index(corner.substr(a + 1, b - a - 1), uv.size());
                if (b != corner.npos)
                    index(corner.substr(b + 1), normals);
                check(tex >= 0 || (mat.diffuse.empty() && mat.opacity.empty()), "Textured face needs UVs.");
                auto [entry, fresh] = remap.emplace(std::tuple{pos, tex, slot}, int(p.mesh.vertices.size()));
                if (fresh) {
                    auto v = positions[pos];
                    if (tex >= 0) {
                        v.u = uv[tex][0] * mat.sx + mat.dx;
                        v.v = 1 - (uv[tex][1] * mat.sy + mat.dy);
                        check(std::abs(v.u) <= 10000 && std::abs(v.v) <= 10000, "UV outside supported range.");
                    }
                    p.mesh.vertices.push_back(v);
                }
                face.push_back(entry->second);
            }
            polygon(p.mesh, std::move(face), slot);
        }
    });
    check(!p.mesh.faces.empty(), "No mesh faces found. Export polygon geometry.");
    auto lo = p.mesh.vertices.front().pos, hi = lo;
    for (auto& v : p.mesh.vertices) {
        lo = {std::min(lo.x, v.pos.x), std::min(lo.y, v.pos.y), std::min(lo.z, v.pos.z)};
        hi = {std::max(hi.x, v.pos.x), std::max(hi.y, v.pos.y), std::max(hi.z, v.pos.z)};
    }
    const Vec3 span = sub(hi, lo);
    const float extent = std::max({span.x, span.y, span.z});
    check(extent > 0, "Empty scene bounds.");
    if (scaleFactor == 0)
        scaleFactor = 8000.f / extent;
    check(std::isfinite(scaleFactor) && scaleFactor > 0 && extent * scaleFactor <= 60000,
          "Scene exceeds track bounds. Use Auto fit.");
    const auto center = scale(add(lo, hi), .5f);
    auto convert = [&](Vec3 v) { return scale(sub(v, center), scaleFactor); };
    for (auto& v : p.mesh.vertices)
        v.pos = convert(v.pos);
    // A closed polyline can supply a starting racing line. Otherwise keep
    // provisional gates editable in AI, without baking a second road.
    scene.route = !linePath.empty();
    if (scene.route) {
        for (auto v : linePath) {
            auto pos = convert(v);
            check(length(pos) < 32760, "Racing line outside the course bounds.");
            p.samples.push_back({pos});
        }
    } else {
        for (int i = 0; i < 16; ++i) {
            float t = float(i) * .3926990817f;
            p.samples.push_back(
                {{.35f * span.x * scaleFactor * std::cos(t), 0, -.35f * span.z * scaleFactor * std::sin(t)}});
        }
    }
    p.route = p.samples;
    p.steps = 1;
    p.description = "Imported OBJ scene. Check collision, starts and the racing line before testing.";
    p.tiles.resize(slots.size());
    scene.png.resize(slots.size());
    for (auto& [key, i] : slots) {
        p.tiles[i].objMaterial = scene.names[i];
        paint(files, materials.at(key), p.tiles[i], scene.png[i]);
    }
    for (const auto& image : scene.png)
        scene.images += !image.empty();
    return scene;
}
} // namespace dkr::track_lab::obj_scene
