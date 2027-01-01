#pragma once
#if defined(__linux__) && !defined(__ANDROID__)
#include <array>
#include <dlfcn.h>
#include <vulkan/vulkan.h>

namespace dkr::runtime::software_renderer {
// A successful RT64 setup has already started queue workers. On a machine
// with *only* software Vulkan, avoid tearing those down mid-launch just to
// recreate the same adapter. Never infer this from a driver or device name.
// Use an independent instance so we do not change Plume's dispatch table.
inline bool only_cpu_vulkan_devices() {
    struct Loader {
        void* handle = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
        ~Loader() {
            if (handle)
                dlclose(handle);
        }
    } loader;
    if (!loader.handle)
        return false;
    const auto lookup = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(loader.handle, "vkGetInstanceProcAddr"));
    if (!lookup)
        return false;
    const auto create = reinterpret_cast<PFN_vkCreateInstance>(lookup(VK_NULL_HANDLE, "vkCreateInstance"));
    const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(dlsym(loader.handle, "vkDestroyInstance"));
    if (!create || !destroy)
        return false;
    VkInstanceCreateInfo config{};
    config.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    VkInstance instance = VK_NULL_HANDLE;
    if (create(&config, nullptr, &instance) != VK_SUCCESS)
        return false;
    const auto enumerate =
        reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(lookup(instance, "vkEnumeratePhysicalDevices"));
    const auto describe =
        reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(lookup(instance, "vkGetPhysicalDeviceProperties"));
    std::array<VkPhysicalDevice, 16> devices{};
    uint32_t count = devices.size();
    bool cpu_only = enumerate && describe && enumerate(instance, &count, devices.data()) == VK_SUCCESS && count > 0 &&
                    count <= devices.size();
    for (uint32_t i = 0; cpu_only && i < count; ++i) {
        VkPhysicalDeviceProperties properties{};
        describe(devices[i], &properties);
        cpu_only = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
    }
    destroy(instance, nullptr);
    return cpu_only;
}
} // namespace dkr::runtime::software_renderer
#endif
