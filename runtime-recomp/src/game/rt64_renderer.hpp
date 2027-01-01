#pragma once

#include "f3ddkr_rt64.hpp"
#include "presentation_counter_policy.hpp"
#include "diagnostics/track_performance.hpp"
#include "online_view_policy.hpp"
#include "rendering/graphics_launch.hpp"
#include "software_renderer.hpp"
#include <utility>
#include "ultramodern/renderer_context.hpp"

#include <cstdint>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <deque>
#include <vector>

namespace RT64 {
struct Application;
}
namespace dkr::runtime::netplay::experimental {
class RenderSnapshot;
class PresentationMailbox;
namespace present_gate {
class Registration;
}
} // namespace dkr::runtime::netplay::experimental

namespace dkr::runtime {
namespace presentation {
struct ReplayPresentation;
}
namespace time_trial {
class TheatreFrames;
}
namespace online_view {
class Pass;
}
struct OwnedDecodeScratch;
class StereoPair;
namespace camera {
class RenderPass;
}

class RT64Renderer final : public ultramodern::renderer::RendererContext {
  public:
    RT64Renderer(std::uint8_t* rdram, ultramodern::renderer::WindowHandle window_handle, bool developer_mode,
                 bool owned_mode = false, std::optional<graphics_launch::GraphicsApi> probe = std::nullopt);
    ~RT64Renderer() override;

    bool valid() override;
    bool update_config(const ultramodern::renderer::GraphicsConfig& old_config,
                       const ultramodern::renderer::GraphicsConfig& new_config) override;
    void enable_instant_present() override;
    void send_dl(const OSTask* task, std::uint8_t* rdram_snapshot) override;
    void update_screen() override;
    void shutdown() override;
    std::uint32_t get_display_framerate() const override;
    float get_resolution_scale() const override;

    // Re-present the last completed VI image with a fresh ImGui frame while
    // online simulation is deliberately parked. This never decodes a new VI
    // or advances authored state.
    void service_online_wait_presentation();
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    void present_owned(std::shared_ptr<const netplay::experimental::RenderSnapshot>,
                       netplay::experimental::PresentationMailbox&);
    void repeat_owned();
    void reap_owned();
    bool owned_capacity_available();
    void set_online_view_session(online_view::Session value) {
        online_view_session_ = std::move(value);
    }
#endif

  private:
    friend graphics_launch::Result graphics_launch::probe_renderer(graphics_launch::GraphicsApi,
                                                                   const std::filesystem::path&);
    void render_dl_locked(const OSTask* task, std::uint8_t* rdram_snapshot,
                          const presentation::ReplayPresentation* replay = nullptr);
    bool present_theatre_frame(std::chrono::steady_clock::time_point now);
    std::unique_ptr<time_trial::TheatreFrames> theatre_frames_;
    void record_track_performance(std::uint8_t* snapshot, track_performance::Clock::time_point start);
    track_performance::Capture track_capture_{};
    std::chrono::steady_clock::time_point last_android_report_{};
    std::chrono::steady_clock::time_point last_cache_sample_{};
    std::mutex presentation_mutex_;
    std::unique_ptr<RT64::Application> application_;
    F3DDKRRT64Bridge f3ddkr_;
    std::unique_ptr<camera::RenderPass> camera_pass_;
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
    std::unique_ptr<StereoPair> stereo_pair_;
#endif
    std::unique_ptr<online_view::Pass> ghost_nameplate_pass_;
    std::vector<std::uint8_t> camera_decoder_;
    float packed_hud_aspect_ = 0.F; // Set only by a completed local half-SBS frame.
    std::uint64_t present_count_ = 0;
    std::uint64_t interpolated_present_count_ = 0;
    presentation_counter::Snapshot completed_presentations_{};
    bool first_successful_presentation_reported_ = false;
    std::chrono::steady_clock::time_point last_wait_presentation_{};
    std::chrono::milliseconds slowest_wait_replay_{};
    std::uint64_t observed_wait_generation_ = 0U;
    bool observed_overlay_visible_ = false;
    bool wait_replay_deferred_logged_ = false;
    software_renderer::Mode render_mode_ = software_renderer::Mode::Hardware;
    int assisted_limit_ = 0;
    bool owned_mode_ = false;
#if defined(DKR_EXPERIMENTAL_RACE_TEST)
    std::unique_ptr<netplay::experimental::present_gate::Registration> owned_registration_;
    std::chrono::steady_clock::time_point last_owned_report_{};
    std::uint64_t last_owned_presentations_ = 0, last_owned_interpolated_ = 0;
    struct OwnedSubmission {
        std::uint64_t workload = 0, present = 0;
        std::shared_ptr<const netplay::experimental::RenderSnapshot> lease;
    };
    std::deque<OwnedSubmission> owned_submissions_; // Hard cap TWO, never a long visual FIFO.
    std::unique_ptr<OwnedDecodeScratch> owned_decode_scratch_;
    online_view::Session online_view_session_;
#endif
};

std::unique_ptr<ultramodern::renderer::RendererContext>
CreateRT64Renderer(std::uint8_t* rdram, ultramodern::renderer::WindowHandle window_handle, bool developer_mode);

// Called from the SDL window thread. The active renderer is lifetime-guarded
// internally, so a reusable game session can shut down without racing this
// presentation-only heartbeat.
void service_online_wait_presentation();

} // namespace dkr::runtime
