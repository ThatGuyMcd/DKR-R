#pragma once

#include "ultramodern/renderer_context.hpp"

#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dkr::updates {
struct Child;
}

namespace dkr::runtime::graphics_launch {

enum class GraphicsApi {
    Auto = static_cast<int>(ultramodern::renderer::GraphicsApi::Auto),
    D3D12 = static_cast<int>(ultramodern::renderer::GraphicsApi::D3D12),
    Vulkan = static_cast<int>(ultramodern::renderer::GraphicsApi::Vulkan),
    Metal = static_cast<int>(ultramodern::renderer::GraphicsApi::Metal),
    Software,
    GpuAssisted,
};
using ultramodern::renderer::SetupResult;

inline constexpr std::string_view probe_argument = "--graphics-probe";
#if defined(__ANDROID__) || defined(DKR_IOS)
inline constexpr bool desktop = false;
#else
inline constexpr bool desktop = true;
#endif

enum class Status {
    Unchecked,
    Checking,
    Ready,
    MissingApi,
    MissingDevice,
    MissingLibraries,
    SurfaceFailed,
    PresentationFailed,
    TimedOut,
    DriverExited,
};

struct Result {
    Status status = Status::Unchecked;
    GraphicsApi api = GraphicsApi::Auto;
    std::string adapter;
    std::string driver;
    std::string detail;
    int max_render_scale = 0;
};

struct Adapter {
    std::string name;
    std::string device_id;
    std::string driver;
};

const char* api_name(GraphicsApi api);
const char* explanation(Status status);
std::string describe(const Result& result);
const char* failure_title(const Result& result, const std::optional<Result>& alternate);
bool show_native_warning(std::string_view reason);
GraphicsApi requested_api();
void use_once(GraphicsApi api, int max_render_scale = 0);
GraphicsApi effective_api(GraphicsApi configured);
int effective_assisted_limit();

// Runs in a separate copy of the runtime. It uses real RT64 startup and never
// opens the user's ROM, saves, settings or crash-report queue.
Result probe_renderer(GraphicsApi api, const std::filesystem::path& progress);
void write_probe_progress(const std::filesystem::path& path, const Result& result);
int run_probe(const char* api, const std::filesystem::path& output);

class Check {
  public:
    Check();
    ~Check();

    void request(GraphicsApi api, bool retry = false);
    void poll();
    void cancel();
    const Result& result() const {
        return result_;
    }
    const std::optional<Result>& alternate() const {
        return alternate_;
    }
    const std::vector<Adapter>& adapters() const {
        return adapters_;
    }
    bool use_alternate();
    bool can_install_software_renderer() const;
    void install_software_renderer();
    bool software_install_active() const;
    const std::string& software_install_message() const {
        return software_install_message_;
    }
    GraphicsApi launch_override() const {
        return launch_override_;
    }
    GraphicsApi requested() const {
        return requested_;
    }
    const std::string& fallback_notice() const {
        return fallback_notice_;
    }

  private:
    void poll_software_install();
    std::unique_ptr<updates::Child> software_installer_;
    std::string software_install_message_;
    bool checking_software_install_ = false;
    void start_probe(GraphicsApi api);
    void finish(Result result);

    std::unique_ptr<dkr::updates::Child> child_;
    std::filesystem::path directory_;
    std::chrono::steady_clock::time_point deadline_;
    GraphicsApi requested_ = GraphicsApi::Auto;
    GraphicsApi probing_ = GraphicsApi::Auto;
    GraphicsApi launch_override_ = GraphicsApi::Auto;
    Result result_;
    std::optional<Result> primary_failure_;
    std::optional<Result> alternate_;
    std::vector<Adapter> adapters_;
    std::string fallback_notice_;
};

} // namespace dkr::runtime::graphics_launch
