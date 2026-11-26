#pragma once
// Horizon has no dynamic loader. devkitPro's libnx does not ship <dlfcn.h>,
// but pinned third-party code (RT64's bundled volk) includes it
// unconditionally. The only compiled use is volk's default loader probe, which
// the Switch renderer never calls: plume loads the static nxvk ICD through
// volkInitializeCustom(vk_icdGetInstanceProcAddr).
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RTLD_LAZY 1
#define RTLD_NOW 2
#define RTLD_LOCAL 0
#define RTLD_GLOBAL 0x100

void* dlopen(const char* filename, int flags);
void* dlsym(void* handle, const char* symbol);
int dlclose(void* handle);
char* dlerror(void);

#ifdef __cplusplus
}
#endif
