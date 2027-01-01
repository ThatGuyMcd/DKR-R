#include "rendering/graphics_launch.hpp"
#if defined(__linux__) && !defined(__ANDROID__)
#include "platform/linux_software_renderer_install.hpp"
#endif
#include "software_renderer.hpp"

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
    if (scenario == "assisted-ready" && api == GraphicsApi::GpuAssisted)
        return {Status::Ready, api, "Test GPU", "Test driver", {}, 8};
    if ((scenario == "assisted-fallback" || scenario == "assisted-crash") && api == GraphicsApi::Software)
        return {Status::Ready, api, "Test CPU", "Test driver", {}};
    if (scenario == "assisted-crash" && api == GraphicsApi::GpuAssisted)
        std::_Exit(27);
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

#if defined(__linux__) && !defined(__ANDROID__)
// The integration fixture replaces the package command in a private mount
// namespace. The production installer has no mechanism for overriding it.
int check_software_install(graphics::Check& probe, std::string_view outcome) {
    check(probe, "missing-device", GraphicsApi::GpuAssisted);
    require(probe.can_install_software_renderer(), "Missing CPU driver must offer installation");
    if (outcome == "ready") {
        require(setenv("DKR_GRAPHICS_TEST_RESULT", "assisted-fallback", 1) == 0,
                "Could not configure the post-install probe");
    }
    probe.install_software_renderer();
    require(probe.software_install_active() && !probe.can_install_software_renderer(),
            "Only one package installation may run at a time");
    using namespace std::chrono_literals;
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (probe.software_install_active() && std::chrono::steady_clock::now() < deadline) {
        probe.poll();
        std::this_thread::sleep_for(5ms);
    }
    require(!probe.software_install_active(), "The package installation status did not finish");
    if (outcome == "ready") {
        require(probe.result().status == Status::Ready && probe.launch_override() == GraphicsApi::Software &&
                    probe.requested() == GraphicsApi::GpuAssisted,
                "A working CPU renderer must apply to the next launch only");
    } else {
        require(probe.result().status != Status::Ready && probe.launch_override() == GraphicsApi::Auto,
                "Failed setup must keep the launch blocked");
        const auto message = outcome == "cancelled" ? "cancelled" : "still cannot open";
        require(probe.software_install_message().find(message) != std::string::npos,
                "Package cancellation and probe failure must have specific results");
    }
    return 0;
}
#endif
} // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string_view(argv[1]) == graphics::probe_argument)
        return graphics::run_probe(argv[2], std::filesystem::u8path(argv[3]));

    graphics::Check probe;
#if defined(__linux__) && !defined(__ANDROID__)
    if (argc == 3 && std::string_view(argv[1]) == "--check-software-install")
        return check_software_install(probe, argv[2]);
    std::istringstream mint("ID=linuxmint\nID_LIKE=\"ubuntu debian\"\n");
    std::istringstream fedora("ID=fedora\n");
    std::istringstream arch("ID=derivative\nID_LIKE='arch'\n");
    std::istringstream steam_os("ID=steamos\nID_LIKE=arch\n");
    const auto mint_install = graphics::linux_software_install_arguments(mint);
    const auto fedora_install = graphics::linux_software_install_arguments(fedora);
    const auto arch_install = graphics::linux_software_install_arguments(arch);
    require(mint_install.size() >= 3 && mint_install.front() == "/usr/bin/apt-get" &&
                mint_install.back() == "libvulkan1",
            "The Debian family must install the distribution Vulkan loader and Lavapipe");
    require(fedora_install.size() >= 3 && fedora_install.front() == "/usr/bin/dnf" &&
                fedora_install.back() == "vulkan-loader",
            "Fedora must install Vulkan from its own repositories");
    require(arch_install.size() >= 3 && arch_install.front() == "/usr/bin/pacman" &&
                arch_install.back() == "vulkan-icd-loader",
            "Arch must use the software raster driver and its matching loader");
    require(graphics::linux_software_install_arguments(steam_os).empty(),
            "A SteamOS system must not be treated as writable desktop Arch");
#endif
    namespace software = dkr::runtime::software_renderer;
    if constexpr (software::supported) {
        software::requested.store(software::Mode::CpuOnly);
        require(graphics::requested_api() == GraphicsApi::Software && software::accurate_required(),
                "Software mode must select the CPU backend and require Accurate");
        software::requested.store(software::Mode::Hardware);
        software::active.store(software::Mode::CpuOnly);
        require(software::accurate_required(), "An active software device must keep Accurate locked until game exit");
        software::active.store(software::Mode::Hardware);
        require(!software::accurate_required(), "A hardware session must allow Modern again");
        {
            software::DeviceSelection select(true);
            require(software::selecting_device, "Software adapter selection was not set");
        }
        require(!software::selecting_device, "Software adapter selection leaked into the next startup");
        check(probe, "one-usable-api", GraphicsApi::Software);
        require(probe.result().api == GraphicsApi::Software && probe.result().status == Status::MissingDevice &&
                    !probe.alternate(),
                "Software selection must not report a hardware fallback as a working software device");
        software::requested.store(software::Mode::GpuAssisted);
        require(graphics::requested_api() == GraphicsApi::GpuAssisted && software::accurate_required(),
                "GPU assistance must select its own backend and require Accurate");
        require(software::clamp_cpu_scale(8) == 2 && software::clamp_cpu_scale(0) == 1 &&
                    software::clamp_assisted_scale(8, 6) == 6 && software::clamp_assisted_scale(10, 8) == 8,
                "Software scales must follow the active backend and device limits");
        check(probe, "assisted-ready", GraphicsApi::GpuAssisted);
        require(probe.result().api == GraphicsApi::GpuAssisted && probe.result().status == Status::Ready &&
                    probe.result().max_render_scale == 8 && probe.fallback_notice().empty(),
                "GPU assistance must expose its qualified render scale");
        for (const char* scenario : {"assisted-fallback", "assisted-crash"}) {
            check(probe, scenario, GraphicsApi::GpuAssisted);
            require(probe.result().status == Status::Ready && probe.result().api == GraphicsApi::Software &&
                        probe.launch_override() == GraphicsApi::Software && !probe.fallback_notice().empty() &&
                        graphics::requested_api() == GraphicsApi::GpuAssisted,
                    "GPU assistance must explain CPU fallback and preserve the GPU preference");
        }
        check(probe, "missing-device", GraphicsApi::GpuAssisted);
        require(probe.result().status == Status::MissingDevice && probe.alternate() &&
                    probe.alternate()->api == GraphicsApi::Software && probe.fallback_notice().empty(),
                "A failed CPU fallback must block launch");
#if defined(__linux__) && !defined(__ANDROID__)
        require(graphics::describe(probe.result()).find("Vulkan-capable graphics card") != std::string::npos &&
                    graphics::describe(*probe.alternate()).find("mesa-vulkan-drivers") != std::string::npos,
                "The Linux warning must distinguish GPU support from the CPU driver requirement");
        const graphics::Result missing_cpu_surface{Status::SurfaceFailed,
                                                   GraphicsApi::Software,
                                                   {},
                                                   {},
                                                   "Installed Vulkan doesn't implement the VK_KHR_surface extension"};
        require(graphics::describe(missing_cpu_surface).find("vulkan-swrast") != std::string::npos,
                "A loader without a surface extension must show CPU driver setup instructions");
        check(probe, "assisted-fallback", GraphicsApi::Auto);
        require(probe.result().status == Status::Ready && probe.result().api == GraphicsApi::Software &&
                    probe.launch_override() == GraphicsApi::Software && !probe.fallback_notice().empty(),
                "Linux Automatic must verify and use the CPU-only backend when hardware is unavailable");
        check(probe, "one-usable-api", GraphicsApi::Auto);
        require(probe.result().status == Status::Ready && probe.result().api == GraphicsApi::Vulkan &&
                    probe.launch_override() == GraphicsApi::Auto,
                "Linux Automatic must keep a working hardware backend");
#endif
        software::requested.store(software::Mode::Hardware);
    } else {
        probe.request(GraphicsApi::Software, true);
        require(probe.result().status == Status::MissingApi && !probe.alternate(),
                "An unsupported software backend must be rejected before launching a probe");
    }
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
