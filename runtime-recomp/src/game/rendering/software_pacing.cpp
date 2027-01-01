#include "software_pacing.hpp"

#include "../guest_call_context.hpp"
#include "../renderer_benchmark_trace.hpp"
#include "../runtime_netplay.hpp"
#include "software_pacing_symbols.hpp"
#include "../software_renderer.hpp"
#include "../time_trial/session.hpp"

#include "recomp.h"

#include <optional>
#include <utility>

namespace {
using dkr::runtime::software_renderer::Mode;
namespace trial = dkr::runtime::time_trial;
namespace pacing = dkr::runtime::software_pacing;

constexpr unsigned TitleMenu = 0;
constexpr unsigned LogosMenu = 1;
constexpr unsigned Ntsc30HzRetraces = 2;
// fb_update promotes a faster cadence on the twentieth on-time update.
constexpr unsigned AcceptNextFasterRetrace = 19;

struct TitleLoad {
    gpr level;
    gpr players;
    gpr cutscene;
};

std::optional<TitleLoad> pending_title_load;

bool local_title_allowed() {
    return pacing::local_title(dkr::runtime::netplay::session().active(), trial::active());
}

bool offline_cpu_only() {
    return dkr::runtime::software_renderer::active.load(std::memory_order_relaxed) == Mode::CpuOnly &&
           !dkr::runtime::netplay::session().active();
}

gpr guest(std::uint32_t address) {
    return static_cast<gpr>(static_cast<std::int32_t>(address));
}
} // namespace

void pacing::reset() {
    pending_title_load.reset();
}

extern "C" void dkr_cpu_only_retrace_recovery(std::uint8_t* rdram, unsigned revision) {
    if (!offline_cpu_only() || !trial::allows_fast_retrace_recovery())
        return;

    const auto& addresses = pacing::symbols::for_revision(revision);
    const auto target = static_cast<unsigned char>(MEM_B(0, guest(addresses.video_delta)));
    if (target > Ntsc30HzRetraces) {
        // Let the existing queue drain measure real delays. A recovered frame
        // no longer has to wait for nineteen more slow ticks before speeding up.
        MEM_B(0, guest(addresses.video_delta_counter)) = AcceptNextFasterRetrace;
        dkr::runtime::renderer_benchmark::record("retrace_recovery", target, revision);
    }
}

extern "C" int dkr_defer_cpu_title_load(std::uint8_t* rdram, recomp_context* context, unsigned revision) {
    if (!local_title_allowed() || pending_title_load)
        return 0;

    const auto& addresses = pacing::symbols::for_revision(revision);
    const auto menu = MEM_W(0, guest(addresses.menu_id));
    const auto delay = MEM_W(0, guest(addresses.menu_delay));
    const auto blackout = MEM_B(0, guest(addresses.draw_frame_timer));
    dkr::runtime::renderer_benchmark::record("title_scene_request", context->r4, revision, menu, delay, blackout);
    if (!pacing::can_defer_title_load(menu, delay, blackout))
        return 0;

    pending_title_load = TitleLoad{context->r4, context->r5, context->r6};
    return 1;
}

extern "C" void dkr_flush_cpu_title_load(std::uint8_t* rdram, recomp_context* context, unsigned revision,
                                         void (*wait_graphics)(std::uint8_t*, recomp_context*),
                                         void (*load_level)(std::uint8_t*, recomp_context*)) {
    const auto load = std::exchange(pending_title_load, std::nullopt);
    if (!load || !local_title_allowed())
        return;

    const auto& addresses = pacing::symbols::for_revision(revision);
    const auto menu = MEM_W(0, guest(addresses.menu_id));
    if ((menu != TitleMenu && menu != LogosMenu) || MEM_W(0, guest(addresses.menu_delay)) != 0)
        return;

    dkr::runtime::GuestCallContext guest_call(*context);
    // The preceding task uses the old scene. Wait here before level_free
    // changes shared state and consume only this task's completion.
    auto& skip_wait = MEM_B(0, guest(addresses.skip_graphics_wait));
    if (!skip_wait) {
        wait_graphics(rdram, guest_call.get());
        MEM_W(0, guest(addresses.screen_status)) = guest_call->r2;
        skip_wait = 1;
        guest_call.reset(*context);
    }

    guest_call->r4 = load->level;
    guest_call->r5 = load->players;
    guest_call->r6 = load->cutscene;
    dkr::runtime::renderer_benchmark::record("title_scene_load_begin", load->level, revision);
    load_level(rdram, guest_call.get());
    dkr::runtime::renderer_benchmark::record("title_scene_load_end", load->level, revision);
}

extern "C" int dkr_keep_cpu_title_cutscene_frame(std::uint8_t* rdram, unsigned revision) {
    if (!local_title_allowed() || pending_title_load)
        return 0;

    // This hook is called only by the menu camera's in-place cutscene switch.
    // The next draw uses the updated camera and the same loaded scene data.
    const auto& addresses = pacing::symbols::for_revision(revision);
    const auto menu = MEM_W(0, guest(addresses.menu_id));
    const auto hold = static_cast<unsigned char>(MEM_B(0, guest(addresses.draw_frame_timer)));
    if (!pacing::keep_camera_frame(menu, hold))
        return 0;
    dkr::runtime::renderer_benchmark::record("title_cutscene_switch", revision, 0);
    return 1;
}
