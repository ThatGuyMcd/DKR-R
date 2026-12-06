#include "magic_codes_menu.hpp"
#include "../guest_call_context.hpp"
#include "../revision_addresses.hpp"
#include "../runtime_code_mods.hpp"
#include "magic_codes_menu_symbols.hpp"
#include <algorithm>
#include <bit>
#include <initializer_list>

namespace dkr::runtime::magic_menu {
namespace {
AtomicSnapshot<const std::string> opened;
using GuestFunction = void (*)(std::uint8_t*, recomp_context*);

gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}

const Symbols& symbols() {
    return revision_addresses::gSelectedRevision.load() == rom::Revision::UsV80 ? symbols80 : symbols77;
}

struct Rows {
    std::shared_ptr<const mods::code::LibraryView> view = library().view();

    int count() const {
        return static_cast<int>(std::ranges::count_if(view->items, &mods::code::LibraryItem::selected));
    }
    const mods::code::LibraryItem& at(int row) const {
        for (const auto& item : view->items) {
            if (item.selected && row-- == 0)
                return item;
        }
        std::terminate();
    }
};

struct Calls {
    std::uint8_t* rdram;
    const recomp_context& live;
    gpr stack;

    Calls(std::uint8_t* memory, const recomp_context& ctx)
        : rdram(memory), live(ctx), stack(guest(static_cast<std::uint32_t>(ctx.r29) - 0x400)) {}

    std::uint32_t call(GuestFunction fn, std::initializer_list<gpr> args) const {
        GuestCallContext ctx(live);
        ctx->r29 = stack;
        gpr* registers[]{&ctx->r4, &ctx->r5, &ctx->r6, &ctx->r7};
        unsigned n = 0;
        for (const auto value : args) {
            if (n < 4)
                *registers[n] = value;
            else
                MEM_W(n * 4, stack) = value;
            ++n;
        }
        fn(rdram, ctx.get());
        return static_cast<std::uint32_t>(ctx->r2);
    }

    gpr string(std::string_view label) const {
        const auto scratch = stack + 0x100;
        for (unsigned i = 0; i < label.size(); ++i)
            MEM_B(i, scratch) = label[i];
        MEM_B(label.size(), scratch) = 0;
        return scratch;
    }
};

std::string title(const mods::code::LibraryItem& item) {
    std::string name = item.name.substr(0, 64);
    for (auto& ch : name) {
        const auto c = static_cast<unsigned char>(ch);
        ch = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c >= 32 && c < 127 ? c : '?';
    }
    return name.empty() ? "CUSTOM CODE" : name;
}
} // namespace

mods::code::LibraryJobs& library() {
    static mods::code::LibraryJobs jobs;
    return jobs;
}

std::shared_ptr<const std::string> selection() {
    return opened.load();
}

const char* status(const mods::code::LibraryItem& item) {
    const auto current = code_mods::frozen();
    const bool active = current && std::ranges::any_of(current->ordered, [&](const auto& package) {
                            return package->digest == item.digest;
                        });
    if (active)
        return item.enabled && item.approved ? "ON" : "OFF NEXT";
    if (!item.approved || !item.compatibility.empty())
        return "LOCKED";
    return item.enabled ? "ON NEXT" : "OFF";
}

void close() {
    opened.store(nullptr);
}
} // namespace dkr::runtime::magic_menu

extern "C" int dkr_magic_codes_list_input(std::uint8_t* rdram, recomp_context* ctx,
                                          dkr::runtime::magic_menu::GuestFunction input,
                                          dkr::runtime::magic_menu::GuestFunction render,
                                          dkr::runtime::magic_menu::GuestFunction sound) {
    using namespace dkr::runtime;
    using namespace magic_menu;
    if (selection())
        return 1; // The owned settings page is using this menu's backdrop.
    const auto& mem = symbols();
    if (MEM_W(0, guest(mem.delay)))
        return 0;

    const int base =
        std::popcount(static_cast<std::uint32_t>(MEM_W(0, guest(revision_addresses::current().UnlockedMagicCodes))));
    auto& cursor = MEM_H(0, guest(mem.selected));
    auto& first = MEM_W(0, guest(mem.first));
    const int visible = MEM_W(0, guest(mem.visible));
    const Rows rows;
    const int count = rows.count();
    if (cursor < base || visible < 1)
        return 0;
    if (count == 0) {
        cursor = base;
        first = std::min<int>(first, base);
        return 0;
    }

    const Calls call(rdram, *ctx);
    unsigned pressed = 0;
    int direction = 0;
    if (MEM_W(0, guest(mem.ignore)) == 0) {
        for (unsigned controller = 0; controller < 4; ++controller) {
            pressed |= call.call(input, {controller});
            direction += MEM_B(controller, guest(mem.vertical));
        }
    }
    constexpr unsigned back = 0x4000, select = 0x8000 | 0x1000;
    if ((pressed & back) || ((pressed & select) && cursor == base + count)) {
        cursor = base;
        first = std::max(0, base - visible + 1);
        return 0; // Retail owns the transition back to Magic Codes.
    }

    auto& blink = MEM_W(0, guest(mem.blink));
    blink = (blink + static_cast<int>(ctx->r4)) & 0x3f;
    call.call(render, {ctx->r4});
    MEM_W(0, guest(mem.ignore)) = 0;
    if (direction == 0)
        direction = (pressed & 0x0800 ? 1 : 0) - (pressed & 0x0400 ? 1 : 0);
    const auto next = std::clamp<int>(cursor - (direction > 0) + (direction < 0), 0, base + count);
    if (next != cursor) {
        cursor = static_cast<std::int16_t>(next);
        first = std::clamp<int>(first, std::max(0, next - visible + 1), next);
        call.call(sound, {0xeb, 0}); // SOUND_MENU_PICK2
    } else if (pressed & select) {
        if (next >= base && next - base < count) {
            opened.store(std::make_shared<const std::string>(rows.at(next - base).digest));
            call.call(sound, {0xef, 0}); // SOUND_SELECT2
        }
    }
    return 1;
}

extern "C" int dkr_magic_codes_draw_rows(std::uint8_t* rdram, recomp_context* ctx,
                                         dkr::runtime::magic_menu::GuestFunction color,
                                         dkr::runtime::magic_menu::GuestFunction draw,
                                         dkr::runtime::magic_menu::GuestFunction width) {
    using namespace dkr::runtime::magic_menu;
    const int top = static_cast<int>(ctx->r16), end = static_cast<int>(ctx->r2);
    if (top >= end)
        return 0;
    const Rows rows;
    const int count = rows.count();
    if (count == 0)
        return 0;

    const Calls call(rdram, *ctx);
    const int base = static_cast<int>(ctx->r19);
    const int selected = MEM_H(0, guest(symbols().selected));
    const int last = base + count;
    const auto display_list = ctx->r21;
    int line = top;
    int y = static_cast<int>(ctx->r18);
    for (; line < end && line <= last; ++line, y += 16) {
        call.call(color, {255, 255, 255, line == selected ? ctx->r30 : 0, 255});
        if (line == last) {
            const auto menu_text = MEM_W(0, ctx->r23);
            const auto label = MEM_W(0x14, menu_text); // Retail menu's localised Return label.
            call.call(draw, {display_list, 160, static_cast<gpr>(y), guest(label), 4});
            continue;
        }

        const auto& item = rows.at(line - base);
        auto name = title(item);
        const auto full = call.string(name);
        const auto current_font = guest(0xffffffffU);
        if (call.call(width, {full, 0, current_font}) > 175) {
            do {
                name.pop_back();
            } while (!name.empty() && call.call(width, {call.string(name + "..."), 0, current_font}) > 175);
            name += "...";
        }
        call.call(draw, {display_list, 48, static_cast<gpr>(y), call.string(name), 0});
        call.call(draw, {display_list, 297, static_cast<gpr>(y), call.string(status(item)), 1});
    }
    call.call(color, {255, 255, 255, 0, 255});
    if (line <= last && (MEM_W(0, guest(symbols().blink)) & 8))
        call.call(draw, {display_list, 160, static_cast<gpr>(y + 5), call.string("MORE"), 4});
    return 1;
}
