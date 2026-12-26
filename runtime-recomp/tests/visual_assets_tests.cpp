#include "../src/game/visual_assets/residency.hpp"
#include <stdexcept>

namespace {
using namespace dkr::visual;
void check(bool ok) {
    if (!ok)
        throw std::runtime_error("visual asset regression");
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
    scene(false);
    scene(true);
    for (unsigned shape = unsigned(Shape::Conifer); shape <= unsigned(Shape::Wheel); ++shape) {
        auto mesh = revolve({-16, 32, 32, 32, {}}, Shape(shape), {}, 0);
        check(!mesh.indices.empty() && mesh.indices.size() % 3 == 0);
        check(*std::max_element(mesh.indices.begin(), mesh.indices.end()) < mesh.vertices.size());
        check(std::any_of(mesh.vertices.begin(), mesh.vertices.end(), [](const auto& v) { return std::abs(v.z) > 1; }));
    }
}
