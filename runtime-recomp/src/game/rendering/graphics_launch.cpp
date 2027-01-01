#include "graphics_launch.hpp"

#if defined(__linux__) && !defined(__ANDROID__)
#include "../platform/linux_software_renderer_install.hpp"
#include <unistd.h>
#endif
#include "../software_renderer.hpp"
#include "../updates/update_process.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#endif

namespace dkr::runtime::graphics_launch {
namespace {
std::atomic once{GraphicsApi::Auto};
std::atomic assisted_limit{0};
constexpr auto timeout = std::chrono::seconds{15};
constexpr auto software_timeout = std::chrono::seconds{22};
#if defined(__linux__) && !defined(__ANDROID__)
constexpr bool automatic_software_fallback = true;
#else
constexpr bool automatic_software_fallback = false;
#endif

#if defined(__linux__) && !defined(__ANDROID__)
constexpr char pkexec_path[] = "/usr/bin/pkexec";
constexpr char pkcon_path[] = "/usr/bin/pkcon";

bool missing_software_driver(const Result& result) {
    return result.api == GraphicsApi::Software &&
           (result.status == Status::MissingApi || result.status == Status::MissingDevice ||
            result.status == Status::MissingLibraries ||
            (result.status == Status::SurfaceFailed && result.detail.find("VK_KHR_surface") != std::string::npos));
}

struct SoftwareInstallCommand {
    const char* executable;
    std::vector<std::string> arguments;
};

std::optional<SoftwareInstallCommand> software_install_command() {
    std::error_code error;
    if (std::filesystem::exists("/run/ostree-booted", error))
        return {};
    std::ifstream release("/etc/os-release");
    if (!release)
        release.open("/usr/lib/os-release");
    auto arguments = linux_software_install_arguments(release);
    if (arguments.empty())
        return {};
    if (access(pkexec_path, X_OK) == 0 && access(arguments.front().c_str(), X_OK) == 0) {
        arguments.insert(arguments.begin(), "--disable-internal-agent");
        return SoftwareInstallCommand{pkexec_path, std::move(arguments)};
    }
    if (access(pkcon_path, X_OK) == 0) {
        return SoftwareInstallCommand{
            pkcon_path, {"--plain", "--noninteractive", "install", arguments[arguments.size() - 2], arguments.back()}};
    }
    return {};
}
#endif

bool supported_api(GraphicsApi api) {
    switch (api) {
    case GraphicsApi::Auto:
    case GraphicsApi::Vulkan:
        return true;
    case GraphicsApi::Software:
    case GraphicsApi::GpuAssisted:
        return software_renderer::supported;
    case GraphicsApi::D3D12:
#if defined(_WIN32)
        return true;
#else
        return false;
#endif
    case GraphicsApi::Metal:
#if defined(__APPLE__)
        return true;
#else
        return false;
#endif
    default:
        return false;
    }
}

GraphicsApi primary_api(GraphicsApi requested) {
    if (requested != GraphicsApi::Auto)
        return requested;
#if defined(_WIN32)
    return GraphicsApi::D3D12;
#elif defined(__APPLE__)
    return GraphicsApi::Metal;
#else
    return GraphicsApi::Vulkan;
#endif
}

GraphicsApi alternate_api(GraphicsApi primary) {
    if (primary == GraphicsApi::Software)
        return GraphicsApi::Auto;
#if defined(_WIN32)
    return primary == GraphicsApi::Vulkan ? GraphicsApi::D3D12 : GraphicsApi::Vulkan;
#elif defined(__APPLE__)
    return primary == GraphicsApi::Vulkan ? GraphicsApi::Metal : GraphicsApi::Vulkan;
#else
    (void)primary;
    return GraphicsApi::Auto;
#endif
}

bool write_result(const std::filesystem::path& path, const Result& result) {
    std::ofstream file(path, std::ios::binary);
    file << static_cast<int>(result.status) << ' ' << static_cast<int>(result.api) << ' ' << std::quoted(result.adapter)
         << ' ' << std::quoted(result.driver) << ' ' << std::quoted(result.detail) << ' ' << result.max_render_scale;
    file.close();
    return static_cast<bool>(file);
}

std::optional<Result> read_result(const std::filesystem::path& path) {
    std::error_code error;
    if (std::filesystem::file_size(path, error) > 2048 || error)
        return {};
    std::ifstream file(path, std::ios::binary);
    int status = 0;
    int api = -1;
    Result result;
    if (!(file >> status >> api >> std::quoted(result.adapter) >> std::quoted(result.driver) >>
          std::quoted(result.detail) >> result.max_render_scale) ||
        status < static_cast<int>(Status::Ready) || status > static_cast<int>(Status::DriverExited) ||
        !supported_api(static_cast<GraphicsApi>(api)) || result.max_render_scale < 0 ||
        result.max_render_scale > software_renderer::assisted_max_scale)
        return {};
    result.status = static_cast<Status>(status);
    result.api = static_cast<GraphicsApi>(api);
    return result;
}

#if defined(_WIN32)
std::string utf8(std::wstring_view value) {
    if (value.empty())
        return {};
    const int count = static_cast<int>(value.size());
    const int length = WideCharToMultiByte(CP_UTF8, 0, value.data(), count, nullptr, 0, nullptr, nullptr);
    std::string result(length, '\0');
    if (length > 0)
        WideCharToMultiByte(CP_UTF8, 0, value.data(), count, result.data(), length, nullptr, nullptr);
    return result;
}
#endif

std::vector<Adapter> detected_adapters() {
    std::vector<Adapter> result;
#if defined(_WIN32)
    // The PnP display class also contains GPUs without a monitor attached.
    constexpr GUID display_class{0x4d36e968, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};
    const auto devices = SetupDiGetClassDevsW(&display_class, nullptr, nullptr, DIGCF_PRESENT);
    if (devices == INVALID_HANDLE_VALUE)
        return result;
    struct DeviceList {
        HDEVINFO handle;
        ~DeviceList() {
            SetupDiDestroyDeviceInfoList(handle);
        }
    } list{devices};
    for (DWORD index = 0; index < 16; ++index) {
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof(info);
        if (!SetupDiEnumDeviceInfo(devices, index, &info))
            break;
        const auto property = [&](DWORD id) -> std::string {
            std::array<wchar_t, 1024> value{};
            if (!SetupDiGetDeviceRegistryPropertyW(devices, &info, id, nullptr, reinterpret_cast<BYTE*>(value.data()),
                                                   sizeof(value), nullptr))
                return {};
            value.back() = L'\0';
            return utf8(value.data());
        };
        auto name = property(SPDRP_FRIENDLYNAME);
        if (name.empty())
            name = property(SPDRP_DEVICEDESC);
        auto id = property(SPDRP_HARDWAREID);
        // Copy only a hardware model ID, never a per-machine device instance ID.
        if (!id.starts_with("PCI\\"))
            continue;
        std::array<wchar_t, 64> version{};
        DWORD size = sizeof(version);
        const auto key = SetupDiOpenDevRegKey(devices, &info, DICS_FLAG_GLOBAL, 0, DIREG_DRV, KEY_QUERY_VALUE);
        if (key != INVALID_HANDLE_VALUE) {
            if (RegGetValueW(key, nullptr, L"DriverVersion", RRF_RT_REG_SZ, nullptr, version.data(), &size) !=
                ERROR_SUCCESS)
                version.front() = L'\0';
            RegCloseKey(key);
        }
        result.push_back({name.empty() ? "PCI display adapter" : std::move(name), std::move(id), utf8(version.data())});
    }
#elif defined(__linux__) && !defined(__ANDROID__)
    std::error_code error;
    const auto read = [](const std::filesystem::path& path) {
        std::string value;
        std::getline(std::ifstream(path), value);
        return value;
    };
    const std::filesystem::directory_iterator end;
    for (std::filesystem::directory_iterator card("/sys/class/drm", error); !error && card != end;
         card.increment(error)) {
        const auto name = card->path().filename().string();
        if (!name.starts_with("card") || name.size() <= 4 ||
            !std::all_of(name.begin() + 4, name.end(), [](char digit) { return digit >= '0' && digit <= '9'; }))
            continue;
        const auto device = card->path() / "device";
        const auto vendor = read(device / "vendor");
        const auto id = read(device / "device");
        if (vendor.empty() || id.empty())
            continue;
        const auto driver = std::filesystem::read_symlink(device / "driver", error).filename().string();
        error.clear();
        const auto version = read(device / "driver/module/version");
        result.push_back({"PCI graphics adapter", vendor + ":" + id, driver + (version.empty() ? "" : " " + version)});
    }
#endif
    return result;
}
} // namespace

const char* api_name(GraphicsApi api) {
    switch (api) {
    case GraphicsApi::Vulkan:
        return "Vulkan";
    case GraphicsApi::D3D12:
        return "Direct3D 12";
    case GraphicsApi::Metal:
        return "Metal";
    case GraphicsApi::Software:
        return "CPU Only Software Rendering";
    case GraphicsApi::GpuAssisted:
        return "GPU Assisted Software Rendering";
    default:
        return "Automatic";
    }
}

const char* explanation(Status status) {
    switch (status) {
    case Status::Unchecked:
        return "Graphics compatibility has not been checked.";
    case Status::Checking:
        return "Checking graphics compatibility...";
    case Status::Ready:
        return "Graphics ready";
    case Status::MissingApi:
        return "The selected graphics API could not start. Check that the graphics driver is installed.";
    case Status::MissingDevice:
        return "The renderer could not find a graphics card and driver that meet this graphics mode's requirements.";
    case Status::MissingLibraries:
        return "Graphics runtime libraries could not load. Extract the complete DKR-R package.";
    case Status::SurfaceFailed:
        return "The graphics driver could not open a game window.";
    case Status::PresentationFailed:
        return "The graphics device opened, but it could not present a frame.";
    case Status::TimedOut:
        return "The graphics check timed out while opening the graphics device.";
    case Status::DriverExited:
        return "The graphics process stopped unexpectedly. See the details before retrying.";
    }
    return "Graphics startup failed.";
}

std::string describe(const Result& result) {
    std::string text = explanation(result.status);
#if defined(__linux__) && !defined(__ANDROID__)
    if (result.api == GraphicsApi::GpuAssisted && result.status == Status::MissingDevice) {
        text = "GPU Assisted requires a Vulkan-capable graphics card and driver. CPU Only uses Mesa Lavapipe instead.";
    }
    if (missing_software_driver(result)) {
        text = "CPU Only needs the Vulkan loader and Mesa Lavapipe. Install mesa-vulkan-drivers on Debian, Ubuntu "
               "or Fedora, or vulkan-swrast on Arch Linux. Restart DKR-R and retry.";
    }
#elif defined(_WIN32)
    if (result.api == GraphicsApi::Software &&
        (result.status == Status::MissingApi || result.status == Status::MissingDevice)) {
        text = "No compatible CPU Vulkan renderer was found. Use the complete Windows ZIP with the software driver.";
    }
#endif
    text += "\nGraphics API: ";
    text += api_name(result.api);
    if (!result.adapter.empty())
        text += "\nAdapter: " + result.adapter;
    if (!result.driver.empty())
        text += "\nDriver: " + result.driver;
    if (!result.detail.empty())
        text += "\n" + result.detail;
    return text;
}

const char* failure_title(const Result& result, const std::optional<Result>& alternate) {
    if (result.api == GraphicsApi::Software &&
        (result.status == Status::MissingApi || result.status == Status::MissingDevice))
        return "Software renderer unavailable";
    if (result.status == Status::MissingDevice && (!alternate || alternate->status == Status::MissingDevice))
        return "No compatible graphics device";
    if (result.status == Status::MissingLibraries && (!alternate || alternate->status == Status::MissingLibraries))
        return "Graphics libraries could not load";
    if (result.status == Status::MissingApi && (!alternate || alternate->status == Status::MissingApi))
        return "Graphics driver or API unavailable";
    return "Graphics startup failed";
}

bool show_native_warning(std::string_view reason) {
    if constexpr (!desktop)
        return false;
    std::string text(reason);
    for (const auto& adapter : detected_adapters())
        text += "\n\nDetected graphics adapter: " + adapter.name + "\n" + adapter.device_id +
                (adapter.driver.empty() ? "" : "\nDriver: " + adapter.driver);
    if (SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "DKR-R couldn't open the Launcher", text.c_str(), nullptr) == 0)
        return true;
    std::fprintf(stderr, "[graphics][launcher] %s\n", text.c_str());
    return false;
}

GraphicsApi requested_api() {
    switch (software_renderer::requested.load()) {
    case software_renderer::Mode::CpuOnly:
        return GraphicsApi::Software;
    case software_renderer::Mode::GpuAssisted:
        return GraphicsApi::GpuAssisted;
    default:
        break;
    }
    const auto configured = static_cast<GraphicsApi>(ultramodern::renderer::get_graphics_config().api_option);
    return supported_api(configured) ? configured : GraphicsApi::Auto;
}

void use_once(GraphicsApi api, int max_render_scale) {
    assisted_limit.store(max_render_scale);
    once.store(api);
}

GraphicsApi effective_api(GraphicsApi configured) {
    const auto choice = once.load();
    return choice == GraphicsApi::Auto ? configured : choice;
}

int effective_assisted_limit() {
    return assisted_limit.load();
}

void write_probe_progress(const std::filesystem::path& path, const Result& result) {
    if (!path.empty())
        write_result(path, result);
}

int run_probe(const char* argument, const std::filesystem::path& output) {
    const std::string_view text(argument);
    int value = -1;
    const auto conversion = std::from_chars(text.data(), text.data() + text.size(), value);
    if (conversion.ec != std::errc{} || conversion.ptr != text.data() + text.size() ||
        !supported_api(static_cast<GraphicsApi>(value)))
        return 2;
    const auto api = static_cast<GraphicsApi>(value);
    auto progress = output;
    progress += ".progress";
    auto result = Result{Status::DriverExited, api, {}, {}, {}};
    try {
        result = probe_renderer(api, progress);
    } catch (const std::exception& error) {
        if (auto last = read_result(progress))
            result = std::move(*last);
        result.status = Status::DriverExited;
        result.detail = error.what();
        result.detail.resize(std::min(result.detail.size(), std::size_t{256}));
    }
    return write_result(output, result) ? 0 : 1;
}

Check::Check() = default;
Check::~Check() {
    cancel();
}

void Check::request(GraphicsApi api, bool retry) {
    if (requested_ == api && !retry && result_.status != Status::Unchecked)
        return;
    if (software_install_active())
        return;
    cancel();
    requested_ = api;
    fallback_notice_.clear();
    software_install_message_.clear();
    launch_override_ = GraphicsApi::Auto;
    primary_failure_.reset();
    alternate_.reset();
    adapters_ = detected_adapters();
    if (!supported_api(api)) {
        result_ = {Status::MissingApi, api, {}, {}, "This platform does not provide this API."};
        return;
    }
    start_probe(api);
}

void Check::start_probe(GraphicsApi api) {
    probing_ = primary_api(api);
    try {
        directory_ = std::filesystem::temp_directory_path() / ("dkrr-graphics-" + dkr::updates::unique_id());
        if (!std::filesystem::create_directory(directory_))
            throw std::runtime_error("Could not create a graphics check directory.");
        child_ = std::make_unique<dkr::updates::Child>(
            dkr::updates::application_executable(),
            std::vector<std::string>{std::string(probe_argument), std::to_string(static_cast<int>(probing_)),
                                     dkr::updates::path_utf8(directory_ / "result")},
            dkr::updates::application_directory());
        result_ = {Status::Checking, probing_, {}, {}, {}};
        deadline_ = std::chrono::steady_clock::now() + (api == GraphicsApi::Software ? software_timeout : timeout);
    } catch (const std::exception& error) {
        finish({Status::DriverExited, probing_, {}, {}, error.what()});
    }
}

void Check::poll() {
    if (software_installer_) {
        poll_software_install();
        return;
    }
    if (!child_)
        return;
    try {
        const int exit = child_->wait(0);
        const auto failure = [&](Status status, std::string detail) {
            auto result = read_result(directory_ / "result.progress").value_or(Result{status, probing_, {}, {}, {}});
            result.status = status;
            if (!result.detail.empty() && !detail.empty())
                result.detail += '\n';
            result.detail += detail;
            return result;
        };
        if (exit < 0) {
            if (std::chrono::steady_clock::now() >= deadline_)
                finish(failure(Status::TimedOut, {}));
            return;
        }
        if (exit == 0) {
            if (auto checked = read_result(directory_ / "result")) {
                finish(std::move(*checked));
                return;
            }
        }
#ifdef _WIN32
        char code[48];
        std::snprintf(code, sizeof(code), "Graphics check exit code: 0x%08lX",
                      static_cast<unsigned long>(child_->windows_exit_code()));
        finish(failure(Status::DriverExited, code));
#else
        finish(failure(Status::DriverExited, "Graphics check exit code: " + std::to_string(exit)));
#endif
    } catch (const std::exception& error) {
        finish({Status::DriverExited, probing_, {}, {}, error.what()});
    }
}

void Check::cancel() {
    if (child_) {
        try {
            child_->terminate();
            child_->wait(100);
        } catch (const std::exception&) {
        }
        child_.reset();
    }
    if (!directory_.empty()) {
        std::error_code error;
        std::filesystem::remove(directory_ / "result", error);
        std::filesystem::remove(directory_ / "result.progress", error);
        std::filesystem::remove(directory_, error);
        directory_.clear();
    }
}

void Check::finish(Result result) {
    cancel();
    std::fprintf(stderr, "[graphics][check] %s\n", describe(result).c_str());
    if (checking_software_install_) {
        checking_software_install_ = false;
        alternate_.reset();
        result_ = std::move(result);
        if (result_.status == Status::Ready) {
            launch_override_ = GraphicsApi::Software;
            software_install_message_ = "CPU renderer ready. Return to Play to start the game.";
        } else {
            software_install_message_ = "The installation finished, but DKR-R still cannot open Lavapipe. "
                                        "Open Technical details for the graphics check result.";
        }
        return;
    }
    if (primary_failure_) {
        alternate_ = std::move(result);
        result_ = std::move(*primary_failure_);
        primary_failure_.reset();
        if (requested_ == GraphicsApi::GpuAssisted && alternate_->status == Status::Ready) {
            fallback_notice_ =
                std::string("GPU assistance unavailable. Using CPU Only. ") + explanation(result_.status);
            use_alternate();
            return;
        }
        if (requested_ == GraphicsApi::Auto && alternate_->api == GraphicsApi::Software &&
            alternate_->status == Status::Ready)
            fallback_notice_ = "Hardware graphics are unavailable. Using CPU Only Software Rendering.";
        if (requested_ == GraphicsApi::Auto && use_alternate())
            return;
    } else {
        const bool software_fallback =
            requested_ == GraphicsApi::GpuAssisted || (automatic_software_fallback && requested_ == GraphicsApi::Auto);
        const auto fallback = software_fallback
                                  ? GraphicsApi::Software
                                  : alternate_api(result.api == GraphicsApi::Auto ? primary_api(probing_) : result.api);
        if (result.status != Status::Ready && (software_fallback || result.status != Status::SurfaceFailed) &&
            fallback != GraphicsApi::Auto) {
            primary_failure_ = std::move(result);
            start_probe(fallback);
            return;
        }
        result_ = std::move(result);
    }
    if (result_.status != Status::Ready) {
        for (const auto& adapter : adapters_)
            std::fprintf(stderr, "[graphics][adapter] %s (%s) driver=%s\n", adapter.name.c_str(),
                         adapter.device_id.c_str(), adapter.driver.c_str());
    }
}

bool Check::use_alternate() {
    if (!alternate_ || alternate_->status != Status::Ready)
        return false;
    result_ = std::move(*alternate_);
    alternate_.reset();
    launch_override_ = result_.api;
    return true;
}

bool Check::software_install_active() const {
    return software_installer_ || checking_software_install_;
}

bool Check::can_install_software_renderer() const {
#if defined(__linux__) && !defined(__ANDROID__)
    if (software_install_active() ||
        (!missing_software_driver(result_) && (!alternate_ || !missing_software_driver(*alternate_))))
        return false;
    static const bool supported = software_install_command().has_value();
    return supported;
#else
    return false;
#endif
}

void Check::install_software_renderer() {
#if defined(__linux__) && !defined(__ANDROID__)
    if (!can_install_software_renderer())
        return;
    const auto command = software_install_command();
    if (!command) {
        software_install_message_ =
            "The system package installer is unavailable. Open Technical details for setup instructions.";
        return;
    }
    try {
        software_installer_ =
            std::make_unique<updates::Child>(command->executable, command->arguments, "/", false, true);
        software_install_message_ = "Approve the system prompt to download and install the CPU renderer.";
    } catch (const std::exception& error) {
        std::fprintf(stderr, "[graphics][lavapipe-install] %s\n", error.what());
        software_install_message_ = "Could not open the system package installer.";
    }
#endif
}

void Check::poll_software_install() {
    try {
        const int exit = software_installer_->wait(0);
        if (exit < 0)
            return;
        software_installer_.reset();
        if (exit == 0) {
            checking_software_install_ = true;
            software_install_message_ = "Checking the installed CPU renderer...";
            start_probe(GraphicsApi::Software);
            return;
        }
        std::fprintf(stderr, "[graphics][lavapipe-install] package installer exit code: %d\n", exit);
        software_install_message_ =
            exit == 126
                ? "CPU renderer installation was cancelled."
                : "The package installation failed. Check your connection or install Lavapipe through your system package manager.";
    } catch (const std::exception& error) {
        software_installer_.reset();
        std::fprintf(stderr, "[graphics][lavapipe-install] %s\n", error.what());
        software_install_message_ = "Could not check the system package installer.";
    }
}
} // namespace dkr::runtime::graphics_launch
