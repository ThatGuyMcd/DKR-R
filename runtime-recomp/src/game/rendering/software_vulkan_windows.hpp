#pragma once

#if defined(_WIN32)
#include "../software_renderer.hpp"

#include <cstdlib>
#include <filesystem>
#include <string>

namespace dkr::runtime::software_renderer {

// A portable install can carry a CPU Vulkan driver and loader beside the
// runtime. Select them only while creating the explicitly requested software
// device. Regular Vulkan launches keep using the system's loader and drivers.
class WindowsVulkanDriver {
  public:
    explicit WindowsVulkanDriver(bool software, bool prepare_title = false) {
        if (!software)
            return;
        std::wstring application(32768, L'\0');
        const auto size = GetModuleFileNameW(nullptr, application.data(), static_cast<DWORD>(application.size()));
        if (size == 0 || size >= application.size())
            return;
        application.resize(size);
        const auto directory = std::filesystem::path(application).parent_path() / L"software-vulkan";
        const auto manifest = directory / L"software_icd.json";
        const auto library = directory / L"vulkan-1.dll";
        std::error_code error;
        if (!std::filesystem::is_regular_file(manifest, error))
            return;

        // If the user supplied a driver explicitly, respect it. The Vulkan
        // backend still rejects any physical device that isn't a CPU device.
        if (GetEnvironmentVariableW(L"VK_DRIVER_FILES", nullptr, 0) != 0 ||
            GetEnvironmentVariableW(L"VK_ICD_FILENAMES", nullptr, 0) != 0)
            return;

        loader_ =
            LoadLibraryExW(library.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!loader_)
            return;
        override_ = SetEnvironmentVariableW(L"VK_DRIVER_FILES", manifest.c_str()) != FALSE;
        if (override_) {
            // Windows Lavapipe compiles the CPU shaders again on each launch.
            // Skipping LLVM's optional optimization passes cuts cold stalls.
            compiler_override_ = set_default(L"GALLIVM_PERF", L"nopt");
            // The native shader workers read this CRT setting after setup.
            // Keep it for the lifetime of this game process, just as if it
            // was supplied on launch. Never overwrite an explicit opt-out.
            if (prepare_title && available_cpu_threads() >= 4 && std::getenv("DKR_CPU_TITLE_PREP") == nullptr)
                _putenv_s("DKR_CPU_TITLE_PREP", "1");
        }
    }

    ~WindowsVulkanDriver() {
        if (compiler_override_)
            SetEnvironmentVariableW(L"GALLIVM_PERF", nullptr);
        if (override_)
            SetEnvironmentVariableW(L"VK_DRIVER_FILES", nullptr);
        if (loader_)
            FreeLibrary(loader_);
    }

    WindowsVulkanDriver(const WindowsVulkanDriver&) = delete;
    WindowsVulkanDriver& operator=(const WindowsVulkanDriver&) = delete;

  private:
    static bool set_default(const wchar_t* key, const wchar_t* value) {
        return GetEnvironmentVariableW(key, nullptr, 0) == 0 && SetEnvironmentVariableW(key, value) != FALSE;
    }

    HMODULE loader_ = nullptr;
    bool override_ = false;
    bool compiler_override_ = false;
};

} // namespace dkr::runtime::software_renderer
#endif
