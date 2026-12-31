#include "../src/game/visual_assets/residency.hpp"
#include "../src/game/visual_assets/rotor_motion.hpp"
#include <stdexcept>

namespace {
using namespace dkr::visual;
void check(bool ok) {
    if (!ok)
        throw std::runtime_error("visual asset regression");
}
void check_uv(const Mesh& mesh) {
    for (const auto& p : mesh.vertices)
        check(p.u >= 0 && p.u <= 1 && p.v >= 0 && p.v <= 1);
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        const auto& a = mesh.vertices.at(mesh.indices[i]);
        const auto& b = mesh.vertices.at(mesh.indices[i + 1]);
        const auto& c = mesh.vertices.at(mesh.indices[i + 2]);
        check(std::abs((b.u - a.u) * (c.v - a.v) - (c.u - a.u) * (b.v - a.v)) > 1e-9F);
    }
}
void motion(bool v80) {
    using namespace dkr::runtime;
    const auto& table = v80 ? revision_addresses::kUsV80 : revision_addresses::kUsV77;
    std::vector<std::uint8_t> ram(vehicle_context::kRdramBytes);
    auto word = [&](unsigned p, unsigned n) { std::memcpy(ram.data() + (p & 0xffffff), &n, 4); };
    auto real = [&](unsigned p, float x) { word(p, std::bit_cast<unsigned>(x)); };
    constexpr unsigned list = 0x80000100, plane = 0x80000300, hover = 0x80000400, driver = 0x80000800;
    word(table.NumberOfRacers, 2);
    word(table.RacersByPort, list);
    word(list, plane);
    word(list + 4, hover);
    word(plane + vehicle_context::kObjectRacerOffset, driver);
    word(hover + vehicle_context::kObjectRacerOffset, driver + 0x400);
    RotorMotion animation;
    auto step = [&](double t) { animation.sample(ram.data(), table, 1, t); };
    step(1);
    step(1.05);
    check(animation.pose(plane).angle > .62F && animation.pose(plane).angle < .64F);
    check(animation.pose(0).turns_per_second == 2.F);
    check(lit_channel(0x12abff, .25F) == 64 && lit_channel(0x12abff >> 8, 1.F) == 171);
    check(lit_channel(255, -1.F) == 0 && lit_channel(255, 2.F) == 255);
    real(driver + 0xb4, 1);
    step(1.10);
    const auto pose = animation.pose(plane);
    check(pose.turns_per_second > RotorPose::idle && pose.turns_per_second < 3);
    check(animation.pose(hover).turns_per_second == RotorPose::idle);
    step(1.10);
    check(animation.pose(plane).angle == pose.angle);
    word(list, hover);
    word(list + 4, plane);
    real(driver + 0x2c, -12);
    for (int i = 1; i <= 15; ++i)
        step(1.10 + i * .05);
    const auto fast = animation.pose(plane);
    check(fast.turns_per_second > 4.4F && fast.turns_per_second <= 4.51F);
    check(fast.trail_step() > pose.trail_step() && fast.trail_step() < .24F);
    check(animation.pose(hover).turns_per_second == RotorPose::idle);
    auto& pause = ram[(table.IsPaused & 0xffffff) ^ 3];
    pause = 1;
    step(1.90);
    check(animation.pose(plane).angle == fast.angle);
    pause = 0;
    real(driver + 0xb4, 0);
    real(driver + 0x2c, 0);
    step(1.95);
    check(animation.pose(plane).turns_per_second < fast.turns_per_second);
    check(animation.pose(plane).turns_per_second > 3);
    word(plane + vehicle_context::kObjectRacerOffset, 0xfffffffc);
    step(2);
    check(animation.pose(plane).turns_per_second == RotorPose::idle);
    animation.sample(ram.data(), table, 2, 2.05);
    check(animation.pose(hover).angle == 0);
    RotorPose a, b;
    for (int i = 0; i < 30; ++i)
        a.advance(1.F / 30, 1, 8);
    for (int i = 0; i < 60; ++i)
        b.advance(1.F / 60, 1, 8);
    check(std::abs(a.angle - b.angle) < .0001F);
    b.advance(.1F, NAN, INFINITY);
    check(std::isfinite(b.angle));
}
void billboard_depth() {
    Rule tree;
    tree.settings.distance = 2.F;
    tree.settings.density = 1.5F;
    check(detail_distance(tree) == 2.F);
    tree.vegetation = true;
    check(detail_distance(tree) == 3.F);
    using Matrix = std::array<std::array<float, 4>, 4>;
    Matrix world{}, local{};
    world[0][3] = .6F;
    world[2][3] = -.8F;
    world[0][2] = .6006F;
    world[2][2] = -.8008F;
    local[0][0] = local[1][1] = local[2][2] = 1;
    local[3] = {35, 10, 498, 500};
    const auto before = local;
    project_sprite_depth(local, world, 1);
    check(local[0] == before[0] && local[1] == before[1] && local[3] == before[3]);
    check(std::abs(local[2][2] + 1.001F) < .00001F && local[2][3] == -1);
    const Rect tile{-64, 64, 128, 128, {}};
    for (const auto depth : {.25F, 1.F, 1.5F}) {
        Options options;
        options.depth = depth;
        options.quality = 2;
        options.density = 1.5F;
        for (unsigned lod : {0U, 1U}) {
            const auto mesh = canopy(tile, {&tile, 1}, Shape::Fronds, options, lod);
            unsigned formerly_clipped = 0;
            for (const auto& p : mesh.vertices) {
                formerly_clipped += before[3][2] + p.z * before[2][2] > before[3][3];
                const float z = local[3][2] + local[2][2] * p.z;
                const float w = local[3][3] + local[2][3] * p.z;
                check(z > 0 && z < w);
            }
            check(formerly_clipped > 0);
        }
    }
    project_sprite_depth(local, Matrix{}, 1);
    check(local[2][2] == 0 && local[2][3] == 0 && local[3] == before[3]);
}
void character_parts() {
    using namespace dkr::mods;
    Catalogue c;
    AssetBank::Overrides stock, additions;
    const auto read = [&](unsigned section, unsigned id) -> View { return stock.at({section, id}); };
    const auto sprite = [](unsigned first) {
        Bytes data(29);
        data[0] = first >> 8;
        data[1] = first & 255;
        data[3] = 16;
        for (unsigned i = 0; i <= 16; ++i)
            data[12 + i] = i;
        return data;
    };
    for (unsigned i = 0; i < 8; ++i) {
        Rule r;
        r.sprite = true;
        r.index = 40 + i;
        r.shape = i < 4 ? Shape::Wheel : i < 6 ? Shape::Fan : Shape::Propeller;
        r.phase = i % 4;
        r.source = "ASSET_SPRITE_VEHICLE_PARTS_" + std::to_string(i);
        c.add(r);
        stock[{12, 40 + i}] = sprite(i * 16);
        for (unsigned tile = 0; tile < 16; ++tile)
            stock[{4, i * 16 + tile}] = Bytes{std::uint8_t(i), std::uint8_t(tile)};
        for (unsigned driver : {0U, 1U}) {
            const unsigned first = 500 + 128 * driver + i * 16;
            additions[{12, 300 + driver * 8 + i}] = sprite(first);
            for (unsigned tile = 0; tile < 16; ++tile)
                additions[{4, first + tile}] = stock.at({4, i * 16 + tile});
        }
    }
    c.bind_character_parts(additions, read);
    check(c.character_parts.size() == 16);
    for (unsigned i = 0; i < 16; ++i) {
        check(c.find(true, 300 + i, 5, {}) == c.find(true, 40 + i % 8, 5, {}));
        check(!c.find(false, 300 + i, 5, {}));
    }
    // An artist's skin, a missing frame, an altered pivot and a disabled
    // phase must not borrow a different driver's otherwise identical sprite.
    additions.at({4, 515})[0] = 33;
    additions.erase({4, 516});
    additions.at({12, 302})[4] = 9;
    c.rules.erase({true, 43});
    c.bind_character_parts(additions, read);
    for (unsigned i : {300U, 301U, 302U, 303U, 311U})
        check(!c.find(true, i, 5, {}));
    check(c.find(true, 308, 5, {}) && c.find(true, 310, 5, {}));
    stock.at({12, 47}) = stock.at({12, 46});
    c.bind_character_parts(additions, read);
    check(!c.find(true, 306, 5, {}) && !c.find(true, 307, 5, {}));
    c.bind_character_parts({}, read);
    check(c.character_parts.empty());
}
void scene(bool v80) {
    Catalogue c;
    c.v80 = v80;
    Rule broad;
    broad.sprite = true;
    broad.index = 7;
    broad.priority = 1;
    c.add(broad);
    Rule narrow = broad;
    narrow.course = 5;
    narrow.position = std::array{1, 2, 3};
    c.add(narrow);
    bool rejected = false;
    try {
        c.add(narrow);
    } catch (const dkr::mods::Error&) {
        rejected = true;
    }
    check(rejected);
    Rule model;
    model.index = 1;
    c.add(model);
    c.sort();
    check(c.find(true, 7, 5, {1, 2, 3})->position.has_value());
    check(!c.find(true, 7, 6, {1, 2, 3})->position);
    check(!c.find(true, 7, 5, {1, 2, 4})->position);
    check(!c.find(false, 7, 5, {1, 2, 3}));
    Rule paint = broad;
    paint.slot = 5;
    paint.course = 5;
    paint.shape = Shape::Paint;
    c.add(paint);
    c.sort();
    // The exact placement still wins over the course repaint. Other
    // instances keep all native batches even if the painted slot is last.
    check(c.find(true, 7, 5, {1, 2, 3})->position.has_value());
    check(!c.find(true, 7, 5, {1, 2, 3}, 5));
    check(!c.find(true, 7, 5, {1, 2, 4}));
    check(!c.find(true, 7, 5, {1, 2, 4}, 0));
    check(c.find(true, 7, 5, {1, 2, 4}, 5)->shape == Shape::Paint);
    check(c.find(true, 7, 6, {1, 2, 4}));
    paint.priority = 0;
    c.add(paint);
    c.sort();
    check(!c.find(true, 7, 5, {1, 2, 3}));
    check(c.find(true, 7, 5, {1, 2, 3}, 5)->priority == 0);
    std::vector<std::uint8_t> ram(8 << 20);
    const auto& symbols = dkr::runtime::resident_assets_symbols::for_revision(v80);
    auto word = [&](unsigned at, std::uint32_t value) { std::memcpy(ram.data() + (at & 0xffffff), &value, 4); };
    auto half = [&](unsigned at, std::uint16_t value) { std::memcpy(ram.data() + (at ^ 2), &value, 2); };
    word(symbols.sprites.count, 1);
    word(symbols.sprites.table, 256);
    word(256, 7);
    word(260, 512);
    half(512, 1);
    half(514, 2);
    word(524, 608);
    word(608, 0x07000000);
    word(616, 0x04000000);
    word(624, 0x05110000);
    word(628, 544);
    word(632, 0x07000000);
    word(640, 0x05110000);
    word(644, 576);
    word(648, 0xe7000000);
    word(656, 0xb8000000);
    word(symbols.models.count, 1);
    word(symbols.models.table, 320);
    word(320, 1);
    word(324, 1024);
    word(1024 + 8, 2048);
    half(1024 + 0x26, 3);
    half(1024 + 0x28, 2);
    word(1024 + 0x38, 1536);
    half(1536 + 16, 2);
    half(1536 + 28, 3);
    Residency r;
    r.scan(ram.data(), c);
    check(r.batches.size() == 4 && r.batches.at(544).total == 2 && r.batches.at(576).part == 1);
    check(r.batches.at(2080).count == 1 && !r.batches.at(2048).sprite);
    word(256, 300);
    r.scan(ram.data(), c);
    check(!r.batches.contains(544));
    c.character_parts.emplace(300, 7);
    r.scan(ram.data(), c);
    check(r.batches.at(544).index == 300 && !c.find(true, 300, 6, {}));
    word(256, 7);
    half(1024 + 0x18, 1);
    r.scan(ram.data(), c);
    check(!r.batches.contains(2048));
    auto& projectile = c.rules.at({false, 1}).front();
    projectile.owner = "billboard-sculpted";
    projectile.source = "ASSET_OBJECTMODEL_MISSILE";
    r.scan(ram.data(), c);
    check(r.batches.contains(2048));
    half(1024 + 0x18, 2);
    r.scan(ram.data(), c);
    check(!r.batches.contains(2048));
    half(1024 + 0x18, 0);
    word(644, 580);
    half(1024 + 0x48, 1);
    r.scan(ram.data(), c);
    check(r.batches.empty());
    word(644, 576);
    word(524, ram.size() - 8);
    word(symbols.models.table, 0xfffffffc);
    r.scan(ram.data(), c);
    check(r.batches.empty());
}
} // namespace
int main() {
    {
        struct Cache {
            unsigned generation = 1, queries = 0;
            std::uint64_t active = 0;
            unsigned getReplacementGeneration() const {
                return generation;
            }
            bool hasReplacement(std::uint64_t key) {
                ++queries;
                return key == active;
            }
        } cache;
        dkr::visual::Mesh material;
        material.texture = 17;
        dkr::visual::EmblemSelection binding;
        check(binding.resolve(material, &cache) == 17 && !cache.queries);
        material.rice_alias = 19;
        check(binding.resolve(material, &cache) == 17);
        cache.active = 19;
        ++cache.generation;
        check(binding.resolve(material, &cache) == 19);
        check(binding.resolve(material, &cache) == 19 && cache.queries == 2);
        auto other = cache;
        other.active = 23;
        check(binding.resolve(material, &other) == 17);
        cache.active = 0;
        ++cache.generation;
        check(binding.resolve(material, &cache) == 17);
    }
    motion(false);
    motion(true);
    check(tyre_colour(0, 0) == Options{}.tyre_rgb);
    check(tyre_colour(99, 0) == Options{}.tyre_rgb);
    check(tyre_colour(unsigned(tyre_palette.size()), 0x1eebb33U) == 0xeebb33U);
    billboard_depth();
    character_parts();
    scene(false);
    scene(true);
    for (unsigned lod : {0U, 1U}) {
        auto budget = [&](const Mesh& m, unsigned max) {
            check_uv(m);
            check(m.solid && !m.indices.empty() && m.indices.size() % 3 == 0 && m.indices.size() <= max * 3);
            for (auto index : m.indices)
                check(index < m.vertices.size());
            for (const auto& v : m.vertices)
                check(std::isfinite(v.x + v.y + v.z));
        };
        for (unsigned quality : {0U, 1U, 2U}) {
            Options options;
            options.quality = quality;
            Rect r{-16, 32, 32, 32, {}, {{0, 0, 0}, {3, 4, 18}, {6, 32, 32}, {30, 0, 31}}};
            for (auto shape : {Shape::Wheel, Shape::Prop, Shape::Relief, Shape::Flower, Shape::Crown})
                check_uv(revolve(r, shape, options, lod));
            auto original = revolve(r, Shape::Wheel, options, lod);
            auto detailed = options;
            detailed.detailed_parts = true;
            auto tyre = revolve(r, Shape::Wheel, detailed, lod);
            budget(tyre, lod ? 440 : 2640);
            check((tyre.indices.size() > original.indices.size()) == (lod == 0));
            for (unsigned choice = 1; choice <= tyre_palette.size(); ++choice) {
                options.tyre_rgb = tyre_colour(choice, 0x6633ffU);
                auto painted = revolve(r, Shape::Wheel, options, lod);
                check(original.indices == painted.indices && original.vertices.size() == painted.vertices.size());
                bool changed = false;
                for (std::size_t i = 0; i < painted.vertices.size(); ++i) {
                    const auto& a = original.vertices[i];
                    const auto& b = painted.vertices[i];
                    check(a.x == b.x && a.y == b.y && a.z == b.z && a.u == b.u && a.v == b.v);
                    if (std::hypot(a.y, a.z) < r.h * .3F)
                        check(a.color == b.color);
                    changed |= a.color != b.color;
                }
                check(changed);
            }
        }
        for (auto shape : {Shape::Fan, Shape::Propeller}) {
            for (unsigned quality : {0U, 1U, 2U}) {
                Options options;
                options.quality = quality;
                const auto parts = make_rotor(shape, lod, options, 1);
                check(parts.size() == (shape == Shape::Fan ? 2 : 1));
                unsigned triangles = 0;
                for (const auto& part : parts) {
                    budget(part, lod ? 100 : 244);
                    triangles += unsigned(part.indices.size() / 3);
                }
                check(triangles <= (lod ? 100 : 244));
                options.detailed_parts = true;
                const auto polished = make_rotor(shape, lod, options, 1);
                check(polished.size() == (shape == Shape::Fan ? 3 : 1));
                for (const auto& part : polished)
                    budget(part, lod ? 120 : 1080);
                if (shape == Shape::Fan) {
                    for (const auto& p : polished.front().vertices) {
                        check(std::hypot(p.x, p.y) < .85F);
                        check(p.z < .30F);
                    }
                    for (const auto& p : polished[1].vertices)
                        check(std::hypot(p.x, p.y) > .87F);
                    for (const auto& p : polished[2].vertices)
                        check(p.z > .31F && p.z < .4F && std::hypot(p.x, p.y) < .94F);
                } else {
                    budget(polished.front(), lod ? 100 : 760);
                }
                if (shape == Shape::Fan) {
                    for (const auto& p : parts.front().vertices)
                        check(std::hypot(p.x, p.y) < .8F);
                    for (const auto& p : parts.back().vertices)
                        check(std::hypot(p.x, p.y) > .79F);
                }
            }
        }
        std::array<Rect, 3> tiles{{{-18, 71, 43, 22, {}}, {-18, 49, 43, 22, {}}, {-4, 27, 11, 22, {}}}};
        for (auto& tile : tiles)
            tile.silhouette.assign(23, {.1F, .9F});
        unsigned triangles = 0;
        for (unsigned i = 0; i < tiles.size(); ++i) {
            auto balloon = make_balloon(tiles, i, lod);
            check_uv(balloon);
            check(!balloon.solid && !balloon.vertices.empty());
            triangles += unsigned(balloon.indices.size() / 3);
            for (auto v : balloon.vertices) {
                check(v.y >= 5 && v.y <= 71 && v.u >= 0 && v.u <= 1 && v.v >= 0 && v.v <= 1);
                check(std::abs(v.x - tiles[i].x - v.u * tiles[i].w) < .001F);
            }
            for (float angle : {.785398F, 1.570796F}) {
                for (auto v : make_balloon(tiles, i, lod, angle).vertices)
                    check(std::abs(v.x - tiles[i].x - v.u * tiles[i].w) < .001F);
            }
            check(triangles <= (lod ? 82 : 218));
        }
    }
    check(opaque_texel(0xa1, 5) && opaque_texel(0xfe, 5) && !opaque_texel(0xf0, 5));
    check(opaque_texel(0xff, 1) && !opaque_texel(0xfe, 1));
    const std::array<Rect, 3> palm{{{-29, 116, 59, 33, {}}, {-34, 83, 67, 29, {}}, {-3, 54, 7, 60, {}}}};
    for (unsigned lod : {0U, 1U}) {
        for (unsigned i = 0; i < palm.size(); ++i) {
            auto m = canopy(palm[i], palm, Shape::Crown, {}, lod);
            for (const auto& p : m.vertices) {
                check(std::abs(p.x - (palm[i].x + p.u * palm[i].w)) < .001F);
                check(std::abs(p.y - (palm[i].top - p.v * palm[i].h)) < .001F);
                if (p.v == 1 && i == 2)
                    check(p.y == -6 && p.z == 0);
                if (i && p.v == 0 && p.x >= palm[i - 1].x && p.x <= palm[i - 1].x + palm[i - 1].w) {
                    auto prev = canopy(palm[i - 1], palm, Shape::Crown, {}, lod);
                    check(std::any_of(prev.vertices.begin(), prev.vertices.end(), [&](const Vertex& q) {
                        return q.x == p.x && q.y == p.y && q.z == p.z && q.color == p.color;
                    }));
                }
            }
        }
    }
    for (unsigned shape = unsigned(Shape::Conifer); shape <= unsigned(Shape::Wheel); ++shape) {
        auto mesh = revolve({-16, 32, 32, 32, {}}, Shape(shape), {}, 0);
        check(!mesh.indices.empty() && mesh.indices.size() % 3 == 0);
        check(*std::max_element(mesh.indices.begin(), mesh.indices.end()) < mesh.vertices.size());
        check(std::any_of(mesh.vertices.begin(), mesh.vertices.end(), [](const auto& v) { return std::abs(v.z) > 1; }));
    }
}
