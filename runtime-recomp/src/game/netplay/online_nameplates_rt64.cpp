#include "online_nameplates_rt64.hpp"
#include "../rendering/native_draw_scope_rt64.hpp"
#include "../netplay/session_chat/race_faces.hpp"
#include "../netplay/session_chat/voice.hpp"
#include "../scenery/local_scenery_arena.hpp"
#include "../scenery/local_scenery_policy.hpp"
#include "../generated/selawik_font.h"
#include "../presentation_identity.hpp"
#include "../time_trial/session.hpp"
#include "gbi/rt64_gbi_rdp.h"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imgui/imstb_truetype.h"
#include <algorithm>
#include <cmath>
#include <bit>
#include <cstring>
#include <vector>

namespace dkr::runtime::online_view {
namespace {
constexpr unsigned TileWidth = 64, Height = 32, FontHeight = 23;
// Texture * primitive colour, including alpha, in both combiner cycles.
// setCombine takes native w0 in the LOW half, w1 in the HIGH half. This
// differs from spelling a display-list packet as (w0 << 32) | w1.
constexpr std::uint32_t TextMux0 = (1U << 20) | (3U << 15) | (1U << 12) | (3U << 9) | (1U << 5) | 3U;
constexpr std::uint32_t TextMux1 = (8U << 28) | (8U << 24) | (1U << 21) | (3U << 18) | (7U << 15) | (7U << 12) |
                                   (7U << 9) | (7U << 6) | (7U << 3) | 7U;
constexpr std::uint64_t TextCombine = (std::uint64_t(TextMux1) << 32) | TextMux0;
static_assert((TextCombine & 31U) == 3U && ((TextCombine >> 53) & 7U) == 1U);
// AA, depth compare (NOT depth write), image read, translucent Z mode,
// alpha blending. Nameplates cannot punch holes into the race's depth image.
constexpr std::uint32_t TextMode = 0x005049D8U;
unsigned codepoint(std::string_view text, std::size_t& i) {
    const unsigned a = static_cast<unsigned char>(text[i++]);
    if (a < 128)
        return a;
    const unsigned n = a >= 0xC2 && a <= 0xDF ? 1 : a >= 0xE0 && a <= 0xEF ? 2 : a >= 0xF0 && a <= 0xF4 ? 3 : 0;
    if (!n || i + n > text.size())
        return '?';
    unsigned value = a & ((1U << (6 - n)) - 1U);
    for (unsigned j = 0; j < n; ++j) {
        const unsigned b = static_cast<unsigned char>(text[i]);
        if ((b & 0xC0) != 0x80)
            return '?';
        value = (value << 6) | (b & 63);
        ++i;
    }
    if (value < 0x80 || (n == 2 && value < 0x800) || (n == 3 && value < 0x10000) || value > 0x10FFFF ||
        (value >= 0xD800 && value <= 0xDFFF))
        return '?';
    return value;
}
// One 32 x 32 RGBA16 tile per shared thumbnail. The outer edge and light
// inset ring preserve the silhouette on both bright skies and dark roads.
constexpr unsigned PortraitBytes = Height * Height * 2;
void write_portrait(std::uint8_t* destination, const dkr::faces::Image& image, bool speaking) {
    std::array<std::uint16_t, Height * Height> pixels{};
    for (unsigned y = 0; y < Height; ++y) {
        for (unsigned x = 0; x < Height; ++x) {
            const int dx = int(2 * x + 1) - int(Height), dy = int(2 * y + 1) - int(Height);
            const int radius2 = dx * dx + dy * dy;
            if (radius2 > 30 * 30)
                continue;
            std::uint16_t colour = radius2 > 28 * 28 ? 0x0001U : (speaking ? 0xFF41U : 0xFFFFU);
            if (radius2 <= 24 * 24) {
                constexpr auto side = dkr::faces::Size;
                const auto source = [](unsigned pos) {
                    return std::clamp((int(pos) - 4) * 6 - 1, 0, int(dkr::faces::Size - 1) * 8);
                };
                const unsigned u = source(x), v = source(y);
                const unsigned x0 = u / 8, y0 = v / 8;
                const auto x1 = std::min(x0 + 1, side - 1), y1 = std::min(y0 + 1, side - 1);
                const unsigned fx = u % 8, fy = v % 8;
                const auto channel = [&](unsigned shift, unsigned mask) {
                    const auto row = [&](unsigned index) {
                        return ((image[index * side + x0] >> shift) & mask) * (8 - fx) +
                               ((image[index * side + x1] >> shift) & mask) * fx;
                    };
                    return ((row(y0) * (8 - fy) + row(y1) * fy + 32) / 64) << shift;
                };
                const auto rgb = channel(11, 31) | channel(5, 63) | channel(0, 31);
                colour = std::uint16_t((rgb & 0xFFC0U) | ((rgb & 31U) << 1) | 1U); // RGB565 -> RGBA5551
            }
            pixels[(y * Height + x) ^ 1U] = colour;
        }
    }
    std::memcpy(destination, pixels.data(), PortraitBytes);
}
struct Label {
    unsigned width = 0, tiles = 0;
    std::uint32_t address = 0;
};
std::string display_name(const std::string& lobby, unsigned owner) {
    auto name = lobby;
    if (name.empty())
        name = "Player " + std::to_string(owner + 1);
    if (name.size() > 24)
        name.resize(24); // Lobby byte limit; decoder also validates UTF-8.
    return name;
}
} // namespace
struct Nameplates::Impl {
    std::array<std::string, 4> names{};
    std::array<std::array<Label, 8>, 4> named{};
    std::array<Label, 8> position{};
    std::string ghost_name;
    Label ghost{};
    Label ghost_outline{};
    bool outline = false;
    std::vector<std::uint8_t> pixels;
    // Own view. Eight names times eight ranks could outgrow the label range and
    // are never needed at once: each text is rasterised when it first shows up
    // and a frame copies only the labels it draws (at most seven).
    struct Cached {
        Label label;
        std::vector<std::uint8_t> pixels;
    };
    std::array<std::string, 8> own_names{};
    std::array<Cached, 8> talking{};
    std::array<std::array<Cached, 9>, 10> own_cache{}; // Ports, position-only and CPU rows. Last column is the hub.
    std::array<std::uint32_t, 8> portraits{};
    void prepare_portraits(const Session& session, std::span<std::uint8_t> decoder, std::uint32_t used,
                           unsigned replaced = 0) noexcept {
        portraits.fill(0);
        if (plan.labels != Labels::NameAndPosition || used > kLabelTextureEnd - portraits.size() * PortraitBytes)
            return;
        // Draw a local disconnected badge even after the member leaves the roster.
        // Never write this into the shared pictures or use it for ordinary AI.
        for (unsigned port = 0; port < portraits.size(); ++port) {
            if (!(replaced & (1U << port)))
                continue;
            static constexpr auto disconnected = [] {
                dkr::faces::Image icon{};
                for (unsigned y = 0; y < dkr::faces::Size; ++y)
                    for (unsigned x = 0; x < dkr::faces::Size; ++x) {
                        const unsigned z = dkr::faces::Size - 1 - y;
                        const bool cross = (x + 1 >= y && x <= y + 1) || (x + 1 >= z && x <= z + 1);
                        icon[y * dkr::faces::Size + x] = cross ? 0xFFFFU : 0xC982U;
                    }
                return icon;
            }();
            const auto address = kLabelTextureEnd - (port + 1U) * PortraitBytes;
            write_portrait(decoder.data() + address, disconnected, false);
            portraits[port] = address;
        }
        try {
            const auto pictures = dkr::faces::room.view();
            if (!pictures.mask)
                return;
            const auto speaking = dkr::voice::room.view(dkr::voice::Clock::now()).speaking;
            for (unsigned slot = 0; slot < session.players && slot < session.ports.size(); ++slot) {
                const unsigned port = session.ports[slot];
                if (port >= pictures.faces.size() || (replaced & (1U << port)) || !(pictures.mask & (1U << port)))
                    continue;
                const auto address = kLabelTextureEnd - (port + 1U) * PortraitBytes;
                write_portrait(decoder.data() + address, pictures.faces[port], (speaking & (1U << port)) != 0);
                portraits[plan.own_view ? port : slot] = address;
            }
        } catch (...) {
            portraits.fill(0); // A missing picture never suppresses a name.
        }
    }
    std::array<Label, 8> own{}; // This frame's label of each port.
    Plan plan;
    std::uint32_t scene = 0;
    bool ready = false, built = false;
    unsigned view = 4, occupied = 0;
    struct Box {
        float left, top, right, bottom;
    };
    std::array<Box, 8> boxes{};
    std::array<BadgeLift, 8> lifts{};
    void draw_label(RT64::State&, const Label&, const hlslpp::float4x4&, IdentitySelector, float x, float y, float z,
                    float object_scale, float opacity, unsigned owner);
    Label raster(const stbtt_fontinfo& font, std::string_view text) {
        return raster(font, text, pixels);
    }
    static Label raster(const stbtt_fontinfo& font, std::string_view text, std::vector<std::uint8_t>& pixels) {
        constexpr unsigned Width = 512;
        std::array<unsigned char, Width * Height> alpha{};
        const float scale = stbtt_ScaleForPixelHeight(&font, float(FontHeight));
        int ascent = 0;
        stbtt_GetFontVMetrics(&font, &ascent, nullptr, nullptr);
        const int baseline = 3 + int(std::lround(float(ascent) * scale));
        float pen = 3;
        for (std::size_t at = 0; at < text.size();) {
            auto cp = codepoint(text, at);
            if (cp < 32 || !stbtt_FindGlyphIndex(&font, int(cp)))
                cp = '?';
            int advance = 0, left = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            stbtt_GetCodepointHMetrics(&font, int(cp), &advance, &left);
            stbtt_GetCodepointBitmapBox(&font, int(cp), scale, scale, &x0, &y0, &x1, &y1);
            const int width = x1 - x0, height = y1 - y0;
            if (pen + float(x1) + 3 >= Width)
                break;
            if (width > 0 && height > 0 && width < 64 && height < 64) {
                std::array<unsigned char, 4096> glyph{};
                stbtt_MakeCodepointBitmap(&font, glyph.data(), width, height, width, scale, scale, int(cp));
                const int x = int(std::lround(pen)) + x0, y = baseline + y0;
                for (int row = 0; row < height; ++row)
                    for (int column = 0; column < width; ++column)
                        if (x + column >= 0 && x + column < int(Width) && y + row >= 0 && y + row < int(Height))
                            alpha[unsigned(y + row) * Width + unsigned(x + column)] =
                                glyph[unsigned(row * width + column)];
            }
            pen += float(advance) * scale;
        }
        Label label;
        label.width = std::clamp(unsigned(std::ceil(pen)) + 3U, 1U, Width);
        label.tiles = (label.width + TileWidth - 1) / TileWidth;
        const auto bytes = label.tiles * TileWidth * Height;
        if (bytes > kLabelTextureEnd - kLabelTextureBegin - pixels.size())
            return {};
        label.address = kLabelTextureBegin + std::uint32_t(pixels.size());
        const auto start = pixels.size();
        pixels.resize(start + bytes);
        for (unsigned tile = 0; tile < label.tiles; ++tile)
            for (unsigned y = 0; y < Height; ++y)
                for (unsigned x = 0; x < TileWidth; ++x) {
                    const int px = int(tile * TileWidth + x);
                    unsigned halo = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            if (px + dx >= 0 && px + dx < int(Width) && int(y) + dy >= 0 && int(y) + dy < int(Height))
                                halo =
                                    std::max(halo, unsigned(alpha[unsigned(int(y) + dy) * Width + unsigned(px + dx)]));
                    const unsigned ink = px < int(Width) ? alpha[y * Width + unsigned(px)] : 0;
                    const auto ia = std::uint8_t((halo ? std::min(15U, ink * 15U / halo) : 0U) << 4 |
                                                 std::min(15U, (halo + 8U) / 17U));
                    pixels[(start + tile * TileWidth * Height + y * TileWidth + x) ^ 3U] = ia;
                }
        return label;
    }
};
Nameplates::Nameplates() : impl_(std::make_unique<Impl>()) {}
Nameplates::~Nameplates() = default;
void Nameplates::prepare(const Session& session, const Plan& plan, std::span<std::uint8_t> decoder,
                         std::uint32_t scene) noexcept {
    auto& p = *impl_;
    p.plan = plan;
    p.scene = scene;
    p.ready = false;
    p.view = 4;
    p.occupied = 0;
    if (!plan.eligible || plan.labels == Labels::Off || decoder.size() < kLabelTextureEnd)
        return;
    try {
        // The split screen has at most four racers; see prepare_own_view for more.
        if (!p.built || !std::equal(p.names.begin(), p.names.end(), session.names.begin())) {
            p.built = false;
            p.ghost_name.clear();
            p.ghost_outline = {};
            p.outline = false;
            p.pixels.clear();
            std::copy_n(session.names.begin(), p.names.size(), p.names.begin());
            stbtt_fontinfo font{};
            if (!stbtt_InitFont(&font, reinterpret_cast<const unsigned char*>(dkr_selawik_semibold_font), 0))
                return;
            for (unsigned rank = 0; rank < 8; ++rank) {
                const auto number = std::to_string(rank + 1);
                p.position[rank] = p.raster(font, number);
                for (unsigned owner = 0; owner < 4; ++owner)
                    p.named[owner][rank] = p.raster(font, number + ". " + display_name(p.names[owner], owner));
            }
            p.built = true;
        }
        if (p.pixels.empty() || p.pixels.size() > kLabelTextureEnd - kLabelTextureBegin)
            return;
        std::memcpy(decoder.data() + kLabelTextureBegin, p.pixels.data(), p.pixels.size());
        p.prepare_portraits(session, decoder, kLabelTextureBegin + std::uint32_t(p.pixels.size()));
        p.ready = true;
    } catch (...) {
        p.ready = false;
    } // Optional labels must never end an online race.
}
void Nameplates::prepare_own_view(const Session& session, const Plan& plan,
                                  std::span<const dkr_owned_draw_event> events, std::span<std::uint8_t> decoder,
                                  std::uint32_t scene) noexcept {
    auto& p = *impl_;
    if (p.scene != scene || !p.plan.own_view || p.plan.owner != plan.owner || p.plan.labels != plan.labels ||
        p.plan.hub != plan.hub || p.plan.label_size != plan.label_size)
        p.lifts = {};
    for (auto& lift : p.lifts)
        lift.next_picture();
    p.plan = plan;
    p.scene = scene;
    p.ready = false;
    p.view = 4;
    p.occupied = 0;
    p.own.fill({});
    if (!plan.eligible || !plan.own_view || plan.labels == Labels::Off || decoder.size() < kLabelTextureEnd)
        return;
    try {
        for (unsigned slot = 0; slot < session.players && slot < session.ports.size(); ++slot) {
            const unsigned port = session.ports[slot];
            if (port < p.own_names.size() && p.own_names[port] != session.names[slot]) {
                p.lifts[port] = {};
                p.own_cache[port].fill({});
                p.talking[port] = {};
                p.own_names[port] = session.names[slot];
            }
        }
        std::uint32_t used = kLabelTextureBegin;
        unsigned replaced = 0;
        for (const auto& e : events) {
            if (e.kind != DKR_OWNED_ONLINE_RACER)
                continue;
            const auto port = e.parameters[0], rank = e.parameters[1]; // Bounds checked by own_view_plan.
            const bool cpu = e.parameters[7] == 1;
            if (port >= p.own_names.size() || (!cpu && session.slot_for_port(port) >= session.players))
                continue;
            if (cpu)
                replaced |= 1U << port;
            const unsigned row = !plan.hub && plan.labels != Labels::NameAndPosition ? 8 : (cpu ? 9 : port);
            const bool visiting = plan.hub && e.parameters[7] == 2 && e.parameters[6] != port + 1U;
            auto& cached = visiting ? p.talking[port] : p.own_cache[row][plan.hub ? 8 : rank - 1];
            if (!cached.label.tiles) {
                stbtt_fontinfo font{};
                if (!stbtt_InitFont(&font, reinterpret_cast<const unsigned char*>(dkr_selawik_semibold_font), 0))
                    return;
                const auto name = cpu ? std::string("CPU") : display_name(p.own_names[port], port);
                auto text = plan.hub ? name : std::to_string(rank);
                if (visiting)
                    text = "Talking to Taj  ·  " + name;
                if (!plan.hub && plan.labels == Labels::NameAndPosition)
                    text += ". " + name;
                cached.pixels.clear();
                cached.label = Impl::raster(font, text, cached.pixels);
            }
            if (cached.pixels.size() > kLabelTextureEnd - used)
                return;
            std::memcpy(decoder.data() + used, cached.pixels.data(), cached.pixels.size());
            p.own[port] = cached.label;
            p.own[port].address = used;
            used += std::uint32_t(cached.pixels.size());
        }
        p.prepare_portraits(session, decoder, used, replaced);
        p.ready = true;
    } catch (...) {
        p.ready = false;
    } // Optional labels must never end an online race.
}
void Nameplates::prepare_ghost(std::string_view name, bool outline, std::span<std::uint8_t> decoder,
                               std::uint32_t scene) noexcept {
    auto& p = *impl_;
    p.plan = {};
    p.scene = scene ^ 0x47484F53U;
    p.portraits.fill(0);
    p.ready = false;
    if ((name.empty() && !outline) || decoder.size() < kLabelTextureEnd)
        return;
    try {
        if (p.ghost_name != name || p.outline != outline || p.pixels.empty()) {
            p.built = false;
            p.ghost_name.clear();
            p.pixels.clear();
            stbtt_fontinfo font{};
            if (!stbtt_InitFont(&font, reinterpret_cast<const unsigned char*>(dkr_selawik_semibold_font), 0))
                return;
            p.ghost = name.empty() ? Label{} : p.raster(font, name);
            p.ghost_outline = outline ? p.raster(font, "<>") : Label{};
            p.ghost_name = name;
            p.outline = outline;
        }
        if (!p.ghost.tiles && !p.ghost_outline.tiles)
            return;
        std::memcpy(decoder.data() + kLabelTextureBegin, p.pixels.data(), p.pixels.size());
        p.ready = true;
    } catch (...) {
        // Ghost names are optional, including when texture allocation fails.
    }
}
void Nameplates::begin_view(unsigned view) {
    impl_->view = view;
    impl_->occupied = 0;
}
void Nameplates::draw(RT64::State& s, const dkr_owned_draw_event& e, const hlslpp::float4x4& camera,
                      IdentitySelector select) {
    auto& p = *impl_;
    const auto owner = e.parameters[0], rank = e.parameters[1];
    if (!p.ready || !select || e.token != p.view || rank < 1 || rank > 8 || !dkr_owned_draw_event_valid(&e))
        return;
    if (p.plan.own_view) { // One view; its own racer is never among the observations.
        p.draw_label(s, p.own[owner], camera, select, std::bit_cast<float>(e.parameters[2]),
                     std::bit_cast<float>(e.parameters[3]), std::bit_cast<float>(e.parameters[4]),
                     std::bit_cast<float>(e.parameters[5]), 1.F, owner);
        return;
    }
    if (owner == p.view || owner >= 4 || (p.plan.focus && p.view != p.plan.owner))
        return;
    const auto& label = p.plan.labels == Labels::NameAndPosition ? p.named[owner][rank - 1] : p.position[rank - 1];
    p.draw_label(s, label, camera, select, std::bit_cast<float>(e.parameters[2]), std::bit_cast<float>(e.parameters[3]),
                 std::bit_cast<float>(e.parameters[4]), std::bit_cast<float>(e.parameters[5]), 1.F, owner);
}
void Nameplates::draw_ghost(RT64::State& s, const time_trial::GhostNameplate& ghost, const hlslpp::float4x4& camera,
                            IdentitySelector select) {
    auto& p = *impl_;
    if (!p.ready || !select)
        return;
    if (ghost.outline)
        p.draw_label(s, p.ghost_outline, camera, select, ghost.position[0], ghost.position[1], ghost.position[2],
                     ghost.scale, ghost.opacity, 1);
    p.draw_label(s, p.ghost, camera, select, ghost.position[0], ghost.position[1], ghost.position[2], ghost.scale,
                 ghost.opacity, 0);
}
void Nameplates::Impl::draw_label(RT64::State& s, const Label& label, const hlslpp::float4x4& camera,
                                  IdentitySelector select, float x, float y, float z, float object_scale, float opacity,
                                  unsigned owner) {
    if (!label.tiles)
        return;
    auto& rsp = *s.rsp;
    auto& rdp = *s.rdp;
    if (rdp.colorCombinerStackSize >= RDP_EXTENDED_STACK_SIZE || rdp.primColorStackSize >= RDP_EXTENDED_STACK_SIZE ||
        rdp.envColorStackSize >= RDP_EXTENDED_STACK_SIZE)
        return;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !std::isfinite(object_scale) ||
        std::abs(x) > 32768 || std::abs(y) > 32768 || std::abs(z) > 32768 || object_scale <= 0 || object_scale > 64)
        return;
    auto anchor = hlslpp::mul(hlslpp::float4(x, y + std::clamp(48.F * object_scale, 28.F, 100.F), z, 1), camera);
    const float w = float(anchor.w);
    if (!std::isfinite(w) || w < 100.F || w > 6000.F)
        return;
    const float nx = float(anchor.x) / w, ny = float(anchor.y) / w, nz = float(anchor.z) / w;
    if (!std::isfinite(nx) || !std::isfinite(ny) || !std::isfinite(nz) || std::abs(nx) > 4 || std::abs(ny) > 1.15F ||
        nz < 0 || nz > 1)
        return;
    const auto& viewport = rsp.viewportStack[rsp.viewportStackSize - 1];
    if (std::abs(float(viewport.scale.x)) < 1 || std::abs(float(viewport.scale.y)) < 1)
        return;
    const float pixel_scale = 4.5F * float(plan.label_size) * .01F / FontHeight;
    const auto portrait = owner < portraits.size() ? portraits[owner] : 0U;
    const unsigned width = label.width + (portrait ? Height : 0U);
    const float half_width = float(width) * pixel_scale * .5F;
    const float screen_x = nx * float(viewport.scale.x) + float(viewport.translate.x);
    float screen_y = -ny * float(viewport.scale.y) + float(viewport.translate.y) - float(Height) * pixel_scale;
    const float height = float(Height) * pixel_scale;
    const bool badge = plan.own_view && portrait;
    // Give the portrait ring clearance above a bouncing kart. Keep the
    // original world depth so walls and tunnels still hide nameplates.
    if (badge)
        screen_y -= height * .5F;
    const float base_y = screen_y;
    unsigned rows = 0;
    const auto overlaps = [&](float top) {
        for (unsigned i = 0; i < occupied; ++i) {
            const auto& b = boxes[i];
            if (screen_x + half_width > b.left && screen_x - half_width < b.right && top + height > b.top &&
                top < b.bottom)
                return true;
        }
        return false;
    };
    while (rows < (plan.own_view ? 8U : 4U) && overlaps(screen_y)) {
        ++rows;
        screen_y -= height + 1;
    }
    if (badge) {
        const auto held = lifts[owner].resolve(rows);
        const float candidate = base_y - float(held) * (height + 1);
        if (held > rows && candidate >= 0 && !overlaps(candidate))
            screen_y = candidate;
    }
    // Resolve after the ordinary lift, which can otherwise push text back
    // behind the portrait. Stack down in this corner and retain world depth.
    if (plan.own_view && plan.hub) {
        const float x_unit = std::abs(float(viewport.scale.x)) / 160.F;
        const float y_unit = std::abs(float(viewport.scale.y)) / 120.F;
        const float view_top = float(viewport.translate.y) - std::abs(float(viewport.scale.y));
        const float right = 160.F + (screen_x + half_width - float(viewport.translate.x)) / x_unit;
        if (hits_hub_portrait(plan, right, (screen_y - view_top) / y_unit, (base_y + height - view_top) / y_unit)) {
            screen_y = std::max(base_y, view_top + HubPortraitBottom * y_unit);
            for (unsigned i = 0; i < occupied && overlaps(screen_y); ++i)
                screen_y += height + 1;
        }
    }
    if (occupied < boxes.size())
        boxes[occupied++] = {screen_x - half_width, screen_y, screen_x + half_width, screen_y + height};
    anchor.y = (float(viewport.translate.y) - screen_y) / float(viewport.scale.y) * w;
    const auto alpha = std::uint32_t(std::clamp((6000.F - w) / 1000.F, 0.F, 1.F) * opacity * 255.F);
    if (!alpha)
        return;
    NativeDrawScope restore(s);
#if defined(DKR_ENHANCED_WATER)
    const auto water = s.waterMaterial;
    s.waterMaterial = {};
    s.updateDrawStatusAttribute(RT64::DrawAttribute::WaterMaterial);
#endif
    auto billboard = hlslpp::float4x4::identity();
    billboard[0] = hlslpp::float4(w * pixel_scale / float(viewport.scale.x), 0, 0, 0);
    billboard[1] = hlslpp::float4(0, -w * pixel_scale / float(viewport.scale.y), 0, 0);
    billboard[2] = hlslpp::float4(0, 0, 0, 0);
    billboard[3] = anchor;
    // Native scenery owns placement bytes 1..128. Labels use 241..248,
    // retaining the native high bit and never matching canonical game draws.
    select(rsp,
           local_scenery::native_identity(presentation::normalise_identity(scene ^ 0x4E414D45U), 0xF0U + owner, view));
    rsp.modelMatrixStack[2] = billboard;
    rsp.modelMatrixStackSize = 3;
    rsp.modelMatrixPhysicalAddressStack[2] = rsp.modelMatrixSegmentedAddressStack[2] = local_scenery::kVertexScratch;
    rsp.modelViewProjChanged = true;
    rsp.modelViewProjInserted = false;
    rsp.clearGeometryMode(G_FOG);
    rdp.setCombine(TextCombine);
    rdp.setOtherMode(G_TF_BILERP | G_TP_PERSP, TextMode);
    rdp.setPrimColor(0, 0, 0xFFFFFF00U | alpha);
    rdp.setEnvColor(0);
    for (unsigned part = 0; part < label.tiles + unsigned(portrait != 0); ++part) {
        const bool picture = portrait && part == 0;
        const unsigned tile = portrait && part ? part - 1 : part;
        const unsigned span = picture ? Height : TileWidth;
        const unsigned left = picture ? 0 : (portrait ? Height : 0U) + tile * TileWidth;
        const auto format = picture ? G_IM_FMT_RGBA : G_IM_FMT_IA;
        const auto size = picture ? G_IM_SIZ_16b : G_IM_SIZ_8b;
        const auto address = picture ? portrait : label.address + tile * TileWidth * Height;
        rdp.setTextureImage(format, size, span, address);
        rdp.setTile(0, format, size, span * (picture ? 2U : 1U) / 8, 0, 0, G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
        rdp.setTileSize(0, 0, 0, (span - 1) * 4, (Height - 1) * 4);
        rdp.loadTile(0, 0, 0, (span - 1) * 4, (Height - 1) * 4);
        for (unsigned v = 0; v < 4; ++v) {
            RT64::RSP::Vertex vertex{};
            vertex.x = std::int16_t(int(left + (v & 1 ? span : 0)) - int(width / 2));
            vertex.y = std::int16_t(v & 2 ? Height : 0);
            vertex.z = 0;
            vertex.color.r = vertex.color.g = vertex.color.b = vertex.color.a = 255;
            std::memcpy(s.RDRAM + local_scenery::kVertexScratch + v * sizeof(vertex), &vertex, sizeof(vertex));
        }
        rsp.setVertex(local_scenery::kVertexScratch, 4, 1);
        for (unsigned v = 0; v < 4; ++v)
            rsp.modifyVertex(std::uint16_t(v + 1), G_MWO_POINT_ST,
                             (std::uint32_t(v & 1 ? (span - 1) * 32 : 0) << 16) | (v & 2 ? (Height - 1) * 32 : 0));
        rsp.drawIndexedTri(1, 2, 3);
        rsp.drawIndexedTri(2, 4, 3);
        s.flush();
    }
#if defined(DKR_ENHANCED_WATER)
    s.waterMaterial = water;
    s.updateDrawStatusAttribute(RT64::DrawAttribute::WaterMaterial);
#endif
}
} // namespace dkr::runtime::online_view
