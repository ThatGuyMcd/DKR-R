#pragma once
#include "project.hpp"
#include <json/json.hpp>
#include <bit>
#include <cmath>
#include <span>
#include <stdexcept>
#include <string_view>

namespace dkr::track_lab::static_glb {
using Json = nlohmann::json;
using Bytes = std::span<const unsigned char>;

// Single embedded GLB only. No URI, sidecar, extension decoder or animation
// lookup. Validate slices once before walking interleaved attributes.
inline void require(bool ok) {
    if (!ok)
        throw std::runtime_error(
            "Invalid GLB. Export one static mesh with applied transforms, triangles and float UVs.");
}
inline unsigned number(const Json& j, unsigned limit) {
    require(j.is_number_integer() && j.get<double>() >= 0 && j.get<double>() <= limit);
    return j.get<unsigned>();
}
inline unsigned field(const Json& j, const char* key, unsigned defaultValue = 0) {
    return j.contains(key) ? number(j.at(key), 0x800000) : defaultValue;
}
inline Bytes slice(Bytes bytes, size_t offset, size_t size) {
    require(offset <= bytes.size() && size <= bytes.size() - offset);
    return bytes.subspan(offset, size);
}
inline unsigned little(Bytes data) {
    unsigned value = 0;
    for (size_t i = 0; i < data.size(); ++i)
        value |= unsigned(data[i]) << (8 * i);
    return value;
}

struct Stream {
    Bytes data;
    unsigned count{}, stride{}, width{};
    unsigned get(unsigned row, unsigned column = 0) const {
        return little(slice(data, size_t(row) * stride + column * width, width));
    }
    float decimal(unsigned row, unsigned column, float limit) const {
        float x = std::bit_cast<float>(get(row, column));
        require(std::isfinite(x) && std::abs(x) <= limit);
        return x;
    }
};

inline Mesh decode(std::string_view file) {
    Bytes bytes(reinterpret_cast<const unsigned char*>(file.data()), file.size());
    auto word = [&](size_t offset) { return little(slice(bytes, offset, 4)); };
    require(word(0) == 0x46546c67 && word(4) == 2 && word(8) == bytes.size() && word(16) == 0x4e4f534a);
    auto jsonSize = word(12);
    require(jsonSize > 0 && jsonSize <= 1024 * 1024 && jsonSize % 4 == 0);
    auto metadata = slice(bytes, 20, jsonSize);
    auto second = 20 + jsonSize;
    require(word(second + 4) == 0x004e4942 && word(second) % 4 == 0 && second + 8 + word(second) == bytes.size());
    auto binary = slice(bytes, second + 8, word(second));
    auto root = Json::parse(metadata.begin(), metadata.end(), [](int depth, Json::parse_event_t, Json&) {
        require(depth < 32);
        return true;
    });
    require(root.at("asset").at("version") == "2.0");
    for (auto field : {"animations", "skins", "extensionsRequired"})
        if (root.contains(field) && !root.at(field).empty())
            throw std::runtime_error("Export a static GLB without animation, skins or required extensions.");
    auto one = [&](const char* name) -> const Json& {
        const auto& entries = root.at(name);
        require(entries.is_array() && entries.size() == 1);
        return entries.at(0);
    };
    const auto& buffer = one("buffers");
    if (buffer.contains("uri"))
        throw std::runtime_error("Embed the geometry in the GLB.");
    auto length = field(buffer, "byteLength");
    require(length && length <= binary.size() && binary.size() - length < 4);
    binary = binary.first(length);
    if (root.contains("nodes")) {
        const auto& node = one("nodes");
        require(field(node, "mesh", 1) == 0 && !node.contains("skin") && !node.contains("children"));
        for (auto name : {"matrix", "scale", "rotation", "translation"})
            if (node.contains(name))
                throw std::runtime_error("Apply transforms in the source model before GLB export.");
    }
    const auto& views = root.at("bufferViews");
    const auto& accessors = root.at("accessors");
    require(views.is_array() && accessors.is_array());
    auto stream = [&](const Json& id, unsigned columns) {
        const auto& a = accessors.at(number(id, 65535));
        require(!a.contains("sparse") && !a.value("normalized", false));
        const auto& view = views.at(number(a.at("bufferView"), 65535));
        require(field(view, "buffer", 1) == 0 && !view.contains("extensions"));
        auto region = slice(binary, field(view, "byteOffset"), field(view, "byteLength"));
        const auto type = field(a, "componentType");
        if (columns == 1)
            require(a.at("type") == "SCALAR" && (type == 5121 || type == 5123 || type == 5125) &&
                    !view.contains("byteStride"));
        else
            require(type == 5126 && a.at("type") == (columns == 2 ? "VEC2" : "VEC3"));
        unsigned width = type == 5121 ? 1 : type == 5123 ? 2 : 4;
        unsigned step = width * columns, stride = field(view, "byteStride", step), offset = field(a, "byteOffset");
        unsigned count = number(a.at("count"), columns == 1 ? 73728 : 100000);
        require(count && offset % width == 0 && field(view, "byteOffset") % width == 0 && stride >= step &&
                stride <= 252 && stride % width == 0);
        return Stream{slice(region, offset, size_t(count - 1) * stride + step), count, stride, width};
    };
    const auto& primitives = one("meshes").at("primitives");
    require(primitives.is_array() && !primitives.empty() && primitives.size() <= 256);
    Mesh result;
    for (const auto& part : primitives) {
        require(field(part, "mode", 4) == 4 && !part.contains("targets") && !part.contains("extensions"));
        const auto& attrib = part.at("attributes");
        auto positions = stream(attrib.at("POSITION"), 3);
        Stream uv, indices;
        if (attrib.contains("TEXCOORD_0")) {
            uv = stream(attrib.at("TEXCOORD_0"), 2);
            require(uv.count == positions.count);
        }
        if (part.contains("indices"))
            indices = stream(part.at("indices"), 1);
        const unsigned corners = indices.count ? indices.count : positions.count;
        require(corners % 3 == 0 && result.faces.size() + corners / 3 <= 24576 &&
                result.vertices.size() + positions.count <= 100000);
        int base = int(result.vertices.size());
        for (unsigned i = 0; i < positions.count; ++i) {
            Vertex vertex{
                {positions.decimal(i, 0, 32767), positions.decimal(i, 1, 32767), positions.decimal(i, 2, 32767)}};
            // glTF texture origin is already top-left.
            if (uv.count) {
                vertex.u = uv.decimal(i, 0, 65536);
                vertex.v = uv.decimal(i, 1, 65536);
            }
            result.vertices.push_back(vertex);
        }
        auto index = [&](unsigned i) {
            unsigned local = indices.count ? indices.get(i) : i;
            require(local < positions.count);
            return base + int(local);
        };
        for (unsigned i = 0; i < corners; i += 3) {
            int a = index(i), b = index(i + 1), c = index(i + 2);
            require(a != b && a != c && b != c);
            result.faces.push_back({a, b, c});
        }
    }
    return result;
}
} // namespace dkr::track_lab::static_glb
