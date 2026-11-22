// Thread naming and priority for Horizon. The pinned runtime implements these
// in ultramodern/src/threads.cpp for Windows, Linux and Apple only; Switch has
// no per-thread name API, so the name stays in the DKR-R log and the priority
// maps onto the Horizon scheduler (lower numeric value runs first).
#include "ultramodern/ultramodern.hpp"

extern "C" {
#include <switch.h>
}

namespace ultramodern {
void set_native_thread_name(const std::string& name) {
    (void)name;
}

void set_native_thread_priority(ThreadPriority pri) {
    // 0x2C is the libnx default. Keep the scheduler and VI work ahead of save
    // and worker threads.
    u32 priority = 0x2C;
    switch (pri) {
    case ThreadPriority::Low:
        priority = 0x30;
        break;
    case ThreadPriority::Normal:
        priority = 0x2C;
        break;
    case ThreadPriority::High:
        priority = 0x28;
        break;
    case ThreadPriority::VeryHigh:
        priority = 0x24;
        break;
    case ThreadPriority::Critical:
        priority = 0x20;
        break;
    default:
        return;
    }
    svcSetThreadPriority(threadGetSelf()->handle, priority);
}
} // namespace ultramodern
