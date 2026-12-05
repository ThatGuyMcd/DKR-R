#include "graphics_launch.hpp"

#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace graphics = dkr::runtime::graphics_launch;
using graphics::GraphicsApi;
using graphics::Status;

// Keep the actual probe process and result transport. Inject only the renderer's
// outcome to exercise unavailable GPUs and backends on every build machine.
namespace dkr::runtime::enhancements {
bool modern_presentation_enabled() {
    return false;
}
} // namespace dkr::runtime::enhancements

namespace ultramodern::renderer {
const GraphicsConfig& get_graphics_config() {
    static const GraphicsConfig config{};
    return config;
}
} // namespace ultramodern::renderer

graphics::Result graphics::probe_renderer(GraphicsApi api, const std::filesystem::path& progress) {
    const char* selected = std::getenv("DKR_GRAPHICS_TEST_RESULT");
    const std::string_view scenario = selected ? selected : "";
    if (scenario == "first-pipeline-crash" || (scenario == "first-pipeline-fallback" && api != GraphicsApi::Vulkan)) {
        write_probe_progress(progress, {Status::PresentationFailed, api, "Legacy test adapter", "Legacy test driver",
                                        "Binding the first game rendering pipeline"});
#ifdef _WIN32
        TerminateProcess(GetCurrentProcess(), 0xC0000005U);
#endif
        std::_Exit(27);
    }
    if (scenario == "first-pipeline-fallback" && api == GraphicsApi::Vulkan)
        return {Status::Ready, api, "Test adapter", "Test driver", {}};
    if (scenario == "one-usable-api" && api == GraphicsApi::Vulkan)
        return {Status::Ready, api, "Test adapter", "Test driver", {}};
    if (scenario == "renderer-crashed")
        std::_Exit(27);
    const auto status = scenario == "missing-library" ? Status::MissingLibraries : Status::MissingDevice;
    return {status, api, {}, {}, {}};
}

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

void check(graphics::Check& probe, const char* scenario, GraphicsApi api) {
#ifdef _WIN32
    require(_putenv_s("DKR_GRAPHICS_TEST_RESULT", scenario) == 0, "Could not select probe scenario");
#else
    require(setenv("DKR_GRAPHICS_TEST_RESULT", scenario, 1) == 0, "Could not select probe scenario");
#endif
    probe.request(api, true);
    using namespace std::chrono_literals;
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (probe.result().status == Status::Checking && std::chrono::steady_clock::now() < deadline) {
        probe.poll();
        if (probe.result().status == Status::Checking)
            std::this_thread::sleep_for(5ms);
    }
    require(probe.result().status != Status::Checking, "Graphics probe did not finish");
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string_view(argv[1]) == graphics::probe_argument)
        return graphics::run_probe(argv[2], std::filesystem::u8path(argv[3]));

    graphics::Check probe;
    check(probe, "missing-device", GraphicsApi::Vulkan);
    require(probe.result().status == Status::MissingDevice && !probe.use_alternate(), "Missing device was not blocked");
    require(std::string_view(graphics::failure_title(probe.result(), probe.alternate())) ==
                "No compatible graphics device",
            "Missing device should be named in the warning");

    check(probe, "missing-library", GraphicsApi::Vulkan);
    require(probe.result().status == Status::MissingLibraries, "Missing runtime was not blocked");
    require(std::string_view(graphics::failure_title(probe.result(), probe.alternate())) ==
                "Graphics libraries could not load",
            "Missing runtime should not be described as incompatible hardware");

    check(probe, "renderer-crashed", GraphicsApi::Vulkan);
    require(probe.result().status == Status::DriverExited, "Unexpected child exit was not contained");
    require(std::string_view(graphics::failure_title(probe.result(), probe.alternate())) == "Graphics startup failed",
            "Unexpected exit should not be described as incompatible hardware");

    check(probe, "first-pipeline-crash", GraphicsApi::Auto);
    require(probe.result().status == Status::DriverExited && probe.result().adapter == "Legacy test adapter" &&
                probe.result().driver == "Legacy test driver" &&
                probe.result().detail.find("Binding the first game rendering pipeline") != std::string::npos,
            "First-pipeline crash lost its adapter, driver or stage");
#ifdef _WIN32
    require(probe.result().detail.find("0xC0000005") != std::string::npos, "Windows exception code was lost");
#endif

#if defined(_WIN32) || defined(__APPLE__)
#if defined(_WIN32)
    constexpr auto configured = GraphicsApi::D3D12;
#else
    constexpr auto configured = GraphicsApi::Metal;
#endif
    check(probe, "one-usable-api", configured);
    require(probe.result().status == Status::MissingDevice, "Explicit graphics choice was overridden without consent");
    require(probe.use_alternate() && probe.result().status == Status::Ready &&
                probe.launch_override() == GraphicsApi::Vulkan,
            "A successful alternate probe should allow the next launch");

    check(probe, "one-usable-api", GraphicsApi::Auto);
    require(probe.result().status == Status::Ready && probe.launch_override() == GraphicsApi::Vulkan,
            "Automatic mode should use the working graphics backend");

    check(probe, "first-pipeline-fallback", configured);
    require(probe.result().status == Status::DriverExited && probe.alternate() &&
                probe.alternate()->status == Status::Ready && probe.launch_override() == GraphicsApi::Auto,
            "An explicit backend must report the pipeline crash before using an alternate");
    check(probe, "first-pipeline-fallback", GraphicsApi::Auto);
    require(probe.result().status == Status::Ready && probe.launch_override() == GraphicsApi::Vulkan,
            "Auto must recover from a first-pipeline crash when the alternate backend works");
#endif

    check(probe, "one-usable-api", GraphicsApi::Vulkan);
    require(probe.result().status == Status::Ready && probe.result().adapter == "Test adapter" &&
                probe.launch_override() == GraphicsApi::Auto,
            "A normal retry should keep the configured API and use the renderer's adapter name");
    return 0;
}
