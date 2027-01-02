#pragma once
#include "project.hpp"
#include "prop_glb.hpp"
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <locale>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace dkr::track_lab {
// Geometry only. Never resolve a material library, script or other dependency.
inline Mesh import_prop(const std::filesystem::path& path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    auto extension = path.extension().string();
    for (char& ch : extension)
        if (ch >= 'A' && ch <= 'Z')
            ch += 'a' - 'A';
    if ((extension != ".obj" && extension != ".glb") || !fs::is_regular_file(path, ec) || fs::is_symlink(path, ec) ||
        ec)
        throw std::runtime_error("Choose a local static OBJ or GLB file.");
    const auto bytes = fs::file_size(path, ec);
    if (ec || bytes > 8 * 1024 * 1024)
        throw std::runtime_error("Cannot read this model or it exceeds 8 MiB.");
    std::ifstream stream(path, std::ios::binary);
    std::string data(bytes, '\0');
    if (!stream.read(data.data(), bytes) || stream.peek() != std::ifstream::traits_type::eof())
        throw std::runtime_error("Could not read a complete model file.");
    if (extension == ".glb") {
        try {
            return static_glb::decode(data);
        } catch (const nlohmann::json::exception&) {
            throw std::runtime_error("Check GLB mesh, buffer and accessor descriptions.");
        }
    }
    if (data.find('\0') != std::string::npos)
        throw std::runtime_error("Could not read a complete text OBJ.");

    std::vector<Vec3> positions;
    std::vector<std::pair<float, float>> coords;
    int normals = 0;
    Mesh mesh;
    // A shared position may have a different UV on each side of a seam.
    std::map<std::pair<int, int>, int> corners;
    // OBJ uses a decimal point even in locales with a decimal comma. Some
    // supported libc++ versions only provide integer std::from_chars.
    std::istringstream decimal;
    decimal.imbue(std::locale::classic());
    std::string_view remaining(data);
    for (int line = 1; !remaining.empty(); ++line) {
        auto check = [line](bool ok) {
            if (!ok)
                throw std::runtime_error("Invalid or unsupported OBJ data at line " + std::to_string(line) +
                                         ". Use static triangles or convex quads with local project materials.");
        };
        auto end = remaining.find('\n');
        auto row = remaining.substr(0, end);
        remaining.remove_prefix(row.size() + (end != std::string_view::npos));
        check(row.size() <= 8192);
        row = row.substr(0, row.find('#'));
        auto next = [&]() {
            auto start = row.find_first_not_of(" \t\r");
            if (start == std::string_view::npos)
                return std::string_view{};
            row.remove_prefix(start);
            auto token = row.substr(0, row.find_first_of(" \t\r"));
            row.remove_prefix(token.size());
            return token;
        };
        auto number = [&](float limit) {
            auto token = next();
            check(!token.empty() && token.front() != '+');
            decimal.clear();
            decimal.str(std::string(token));
            float value{};
            decimal >> std::noskipws >> value;
            check(decimal && decimal.eof() && std::isfinite(value) && std::abs(value) <= limit);
            return value;
        };
        auto index = [&](std::string_view token, int count) {
            check(!token.empty());
            int value{};
            auto result = std::from_chars(token.data(), token.data() + token.size(), value);
            check(result.ec == std::errc{} && result.ptr == token.data() + token.size() && value != 0 &&
                  value >= -count && value <= count);
            return value < 0 ? count + value : value - 1;
        };
        auto kind = next();
        if (kind.empty() || kind == "o" || kind == "g" || kind == "s" || kind == "usemtl" || kind == "mtllib")
            continue;
        if (kind == "v") {
            check(positions.size() < 100000);
            positions.push_back({number(32767), number(32767), number(32767)});
        } else if (kind == "vt") {
            check(coords.size() < 100000);
            float u = number(65536);
            coords.emplace_back(u, 1.f - number(65536));
        } else if (kind == "vn") {
            check(++normals <= 100000);
            for (int i = 0; i < 3; ++i)
                number(65536);
        } else if (kind == "f") {
            int ids[4]{}, count = 0;
            for (auto token = next(); !token.empty(); token = next()) {
                check(count < 4);
                auto slash = token.find('/');
                int position = index(token.substr(0, slash), int(positions.size()));
                int uv = -1;
                if (slash != std::string_view::npos) {
                    token.remove_prefix(slash + 1);
                    auto second = token.find('/');
                    if (second != 0)
                        uv = index(token.substr(0, second), int(coords.size()));
                    if (second != std::string_view::npos)
                        index(token.substr(second + 1), normals);
                }
                auto [it, added] = corners.emplace(std::make_pair(position, uv), int(mesh.vertices.size()));
                if (added) {
                    Vertex v{positions[position]};
                    if (uv >= 0) {
                        v.u = coords[uv].first;
                        v.v = coords[uv].second;
                    }
                    mesh.vertices.push_back(v);
                }
                ids[count++] = it->second;
            }
            check(count >= 3 && mesh.faces.size() + count - 2 <= 24576);
            Vec3 first{};
            for (int i = 0; i < count; ++i) {
                auto a = mesh.vertices[ids[i]].pos, b = mesh.vertices[ids[(i + 1) % count]].pos,
                     c = mesh.vertices[ids[(i + 2) % count]].pos;
                Vec3 ab{b.x - a.x, b.y - a.y, b.z - a.z}, ac{c.x - a.x, c.y - a.y, c.z - a.z};
                Vec3 normal{ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z, ab.x * ac.y - ab.y * ac.x};
                if (!i)
                    first = normal;
                check(first.x * normal.x + first.y * normal.y + first.z * normal.z > 0);
            }
            mesh.faces.push_back({ids[0], ids[1], ids[2]});
            if (count == 4)
                mesh.faces.push_back({ids[0], ids[2], ids[3]});
        } else
            check(false);
        check(next().empty());
    }
    if (mesh.faces.empty())
        throw std::runtime_error("The OBJ contains no triangles.");
    return mesh;
}
} // namespace dkr::track_lab
