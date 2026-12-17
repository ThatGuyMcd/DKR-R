#pragma once
#include <cstddef>
#include <cstdint>
#include <span>

#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && __has_include(<linux/userfaultfd.h>)
#include <array>
#include <fcntl.h>
#include <linux/fs.h>
#include <linux/userfaultfd.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#if defined(SYS_userfaultfd) && defined(UFFD_FEATURE_WP_ASYNC) && defined(PM_SCAN_CHECK_WPASYNC)
#define DKR_HAS_ASYNC_WRITE_WATCH
#endif
#endif

namespace dkr::online_stability {
// Optional Linux fast path. The sole guest writer is stopped for the whole
// scan and copy. Only track pages fully inside the guest allocation. A page
// reported as written must still be compared with the last captured bytes.
class LinuxWriteWatch {
#ifdef DKR_HAS_ASYNC_WRITE_WATCH
    int faults_ = -1, map_ = -1;
    pid_t owner_ = 0;
    std::uintptr_t begin_ = 0, end_ = 0;
    std::array<page_region, 256> regions_;
    std::size_t next_ = 0, count_ = 0;

    bool attach() {
        faults_ = static_cast<int>(syscall(SYS_userfaultfd, UFFD_USER_MODE_ONLY | O_CLOEXEC | O_NONBLOCK));
        if (faults_ < 0)
            return false;
        uffdio_api api{};
        api.api = UFFD_API;
        api.features = UFFD_FEATURE_WP_ASYNC;
        if (ioctl(faults_, UFFDIO_API, &api) || !(api.features & UFFD_FEATURE_WP_ASYNC))
            return false;
        map_ = open("/proc/self/pagemap", O_RDONLY | O_CLOEXEC);
        if (map_ < 0)
            return false;
        uffdio_register region{};
        region.range = {begin_, end_ - begin_};
        region.mode = UFFDIO_REGISTER_MODE_WP;
        if (ioctl(faults_, UFFDIO_REGISTER, &region))
            return false;
        uffdio_writeprotect wp{};
        wp.range = region.range;
        wp.mode = UFFDIO_WRITEPROTECT_MODE_WP;
        return ioctl(faults_, UFFDIO_WRITEPROTECT, &wp) == 0;
    }

  public:
    explicit LinuxWriteWatch(std::span<std::uint8_t> ram) {
        // Avoid restricted syscalls under a sandbox and keep small guests on
        // the portable path. No privileges, handler threads or system changes.
        if (ram.size() < (1U << 20) || sysconf(_SC_PAGESIZE) != 4096 || prctl(PR_GET_SECCOMP, 0, 0, 0, 0) != 0)
            return;
        const auto start = reinterpret_cast<std::uintptr_t>(ram.data());
        constexpr std::uintptr_t mask = 4095;
        begin_ = (start + mask) & ~mask;
        end_ = (start + ram.size()) & ~mask;
        owner_ = getpid();
        if (!attach())
            reset();
    }
    LinuxWriteWatch(const LinuxWriteWatch&) = delete;
    LinuxWriteWatch& operator=(const LinuxWriteWatch&) = delete;
    ~LinuxWriteWatch() {
        reset();
    }
    void reset() noexcept {
        if (faults_ >= 0)
            close(faults_);
        if (map_ >= 0)
            close(map_);
        faults_ = map_ = -1;
    }
    bool scan() noexcept {
        if (map_ < 0)
            return false;
        pm_scan_arg request{};
        request.size = sizeof(request);
        request.start = begin_;
        request.end = end_;
        request.flags = PM_SCAN_CHECK_WPASYNC | PM_SCAN_WP_MATCHING;
        request.vec = reinterpret_cast<std::uintptr_t>(regions_.data());
        request.vec_len = regions_.size();
        request.category_mask = request.return_mask = PAGE_IS_WRITTEN;
        const int n = owner_ == getpid() ? ioctl(map_, PAGEMAP_SCAN, &request) : -1;
        if (n < 0 || request.walk_end != end_ || static_cast<std::size_t>(n) > regions_.size()) {
            reset();
            return false;
        }
        next_ = 0;
        count_ = static_cast<std::size_t>(n);
        return true;
    }
    // Queries are monotonic and logical pages can straddle OS pages.
    bool written(const std::uint8_t* data, std::size_t size) noexcept {
        const auto address = reinterpret_cast<std::uintptr_t>(data);
        if (address < begin_ || address + size > end_)
            return true;
        while (next_ < count_ && regions_[next_].end <= address)
            ++next_;
        return next_ < count_ && regions_[next_].start < address + size;
    }
#else
  public:
    explicit LinuxWriteWatch(std::span<std::uint8_t>) {}
    void reset() noexcept {}
    bool scan() noexcept {
        return false;
    }
    bool written(const std::uint8_t*, std::size_t) noexcept {
        return true;
    }
#endif
};
} // namespace dkr::online_stability
#undef DKR_HAS_ASYNC_WRITE_WATCH
