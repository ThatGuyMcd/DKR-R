#include "graphics_launch.hpp"

#include "runtime_enhancements.hpp"
#include "updates/update_process.hpp"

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
constexpr auto timeout = std::chrono::seconds{15};

bool supported_api(GraphicsApi api) {
    switch (api) {
    case GraphicsApi::Auto:
    case GraphicsApi::Vulkan:
        return true;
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
         << ' ' << std::quoted(result.driver) << ' ' << std::quoted(result.detail);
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
          std::quoted(result.detail)) ||
        status < static_cast<int>(Status::Ready) || status > static_cast<int>(Status::DriverExited) ||
        !supported_api(static_cast<GraphicsApi>(api)))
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
    return enhancements::modern_presentation_enabled() ? ultramodern::renderer::get_graphics_config().api_option
                                                       : GraphicsApi::Auto;
}

void use_once(GraphicsApi api) {
    once.store(api);
}

GraphicsApi effective_api(GraphicsApi configured) {
    const auto choice = once.load();
    return choice == GraphicsApi::Auto ? configured : choice;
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
    cancel();
    requested_ = api;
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
        deadline_ = std::chrono::steady_clock::now() + timeout;
    } catch (const std::exception& error) {
        finish({Status::DriverExited, probing_, {}, {}, error.what()});
    }
}

void Check::poll() {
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
    if (primary_failure_) {
        alternate_ = std::move(result);
        result_ = std::move(*primary_failure_);
        primary_failure_.reset();
        if (requested_ == GraphicsApi::Auto && use_alternate())
            return;
    } else {
        const auto fallback = alternate_api(result.api == GraphicsApi::Auto ? primary_api(probing_) : result.api);
        if (result.status != Status::Ready && result.status != Status::SurfaceFailed && fallback != GraphicsApi::Auto) {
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
} // namespace dkr::runtime::graphics_launch
