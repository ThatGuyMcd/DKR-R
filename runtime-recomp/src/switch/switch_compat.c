// devkitA64 newlib gaps the DKR-R runtime needs on Horizon.
//
// Horizon commits memory eagerly and its newlib has no <sys/mman.h>, no
// getpagesize and no quick_exit. flock(), geteuid() and the reentrant
// getentropy backend are declared but not implemented by the Horizon
// libraries.
#include <errno.h>
#include <fcntl.h>
#include <regex.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <pwd.h>
#include <signal.h>
#include <sys/reent.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <switch/kernel/random.h>
#include <switch/kernel/svc.h>
#include <switch/result.h>

#include "sys/mman.h"

#define DKR_SWITCH_PAGE_SIZE 4096U

static size_t page_rounded(size_t length) {
    return (length + DKR_SWITCH_PAGE_SIZE - 1U) & ~(size_t)(DKR_SWITCH_PAGE_SIZE - 1U);
}

void* mmap(void* address, size_t length, int protection, int flags, int fd, off_t offset) {
    // The runtime's only patterns are anonymous private mappings, optionally
    // followed by mprotect. There is no demand paging here: hand back a fully
    // writable, zero-filled block of the requested size.
    (void)address;
    (void)protection;
    (void)flags;
    (void)fd;
    (void)offset;
    if (length == 0) {
        errno = EINVAL;
        return MAP_FAILED;
    }
    void* memory = aligned_alloc(DKR_SWITCH_PAGE_SIZE, page_rounded(length));
    if (memory == NULL) {
        errno = ENOMEM;
        return MAP_FAILED;
    }
    memset(memory, 0, page_rounded(length));
    return memory;
}

int munmap(void* address, size_t length) {
    (void)length;
    free(address);
    return 0;
}

int mprotect(void* address, size_t length, int protection) {
    (void)address;
    (void)length;
    (void)protection;
    return 0;
}

int getpagesize(void) {
    return (int)DKR_SWITCH_PAGE_SIZE;
}

// newlib declares flock() but the Horizon backend does not implement it.
// A homebrew .nro is the only process touching its own files, so the lock is
// advisory bookkeeping; the atomic-replace paths still validate every write.
int flock(int fd, int operation) {
    (void)fd;
    (void)operation;
    return 0;
}

// The installer lock treats a non-root process differently. Horizon homebrew
// runs as the application process without a POSIX uid; report root so the
// lock file keeps its created mode instead of trying chmod paths the SD card
// rejects anyway.
uid_t geteuid(void) {
    return 0;
}

// libc's getentropy() wrapper calls the reentrant backend, which newlib ships
// without a Horizon implementation. Back it with the CSRNG service.
int _getentropy_r(struct _reent* reent, void* buffer, size_t length) {
    (void)reent;
    if (buffer == NULL && length != 0) {
        errno = EFAULT;
        return -1;
    }
    randomGet(buffer, length);
    return 0;
}

void quick_exit(int status) {
    _Exit(status);
}

// newlib has no openat()/unlinkat(). The profile store always passes AT_FDCWD,
// so resolve against the process working directory; other descriptors are not
// used by the runtime.
#ifndef AT_FDCWD
#define AT_FDCWD (-100)
#endif

int openat(int dirfd, const char* pathname, int flags, ...) {
    mode_t mode = 0;
    if ((flags & O_CREAT) != 0) {
        va_list args;
        va_start(args, flags);
        mode = (mode_t)va_arg(args, unsigned int);
        va_end(args);
    }
    if (dirfd != AT_FDCWD) {
        errno = ENOSYS;
        return -1;
    }
    return open(pathname, flags, mode);
}

int unlinkat(int dirfd, const char* pathname, int flags) {
    if (dirfd != AT_FDCWD) {
        errno = ENOSYS;
        return -1;
    }
    (void)flags;
    return unlink(pathname);
}

// newlib has no posix_memalign(); back it with the same aligned allocation as
// the mmap shim. Alignment must be a power of two.
int posix_memalign(void** memptr, size_t alignment, size_t size) {
    const size_t rounded = (size + alignment - 1U) & ~(alignment - 1U);
    void* memory = aligned_alloc(alignment, rounded == 0 ? alignment : rounded);
    if (memory == NULL)
        return ENOMEM;
    *memptr = memory;
    return 0;
}

// Mesa and the profile store query a few POSIX limits. Horizon's applet pool is
// shared and has no POSIX accounting; report the kernel counters where they
// exist and fixed values otherwise.
long sysconf(int name) {
    switch (name) {
    case _SC_PAGESIZE:
        return DKR_SWITCH_PAGE_SIZE;
    case _SC_NPROCESSORS_CONF:
    case _SC_NPROCESSORS_ONLN:
        return 3;
    case _SC_PHYS_PAGES:
    case _SC_AVPHYS_PAGES: {
        u64 total = 0;
        u64 used = 0;
        if (R_SUCCEEDED(svcGetSystemInfo(&total, InfoType_TotalMemorySize, 0, 0)) &&
            R_SUCCEEDED(svcGetSystemInfo(&used, InfoType_UsedMemorySize, 0, 0)) && total > used) {
            const u64 bytes = name == _SC_PHYS_PAGES ? total : total - used;
            if (bytes > 0)
                return (long)(bytes / DKR_SWITCH_PAGE_SIZE);
        }
        // Firmware may deny the kernel counters to applets (observed on
        // 23.0.1: both values report zero). NVK only needs a plausible non-zero
        // heap, so use the value nxvk's own smoke shim validates.
        return (long)((name == _SC_PHYS_PAGES ? 3ULL * 1024ULL * 1024ULL * 1024ULL
                                               : 1536ULL * 1024ULL * 1024ULL) /
                      DKR_SWITCH_PAGE_SIZE);
    }
    default:
        return -1;
    }
}

// Homebrew runs as the application process without POSIX credentials.
uid_t getuid(void) {
    return 0;
}

gid_t getgid(void) {
    return 0;
}

gid_t getegid(void) {
    return 0;
}

// No child processes can be spawned on Horizon; the input/update helpers report
// a missing child instead of blocking.
pid_t waitpid(pid_t pid, int* status, int options) {
    (void)pid;
    (void)status;
    (void)options;
    errno = ECHILD;
    return -1;
}

int dirfd(DIR* dir) {
    (void)dir;
    return -1;
}

int fstatat(int fd, const char* path, struct stat* status, int flags) {
    if (fd != AT_FDCWD) {
        errno = ENOSYS;
        return -1;
    }
    (void)flags;
    return stat(path, status);
}

int pthread_sigmask(int how, const sigset_t* set, sigset_t* oldset) {
    (void)how;
    (void)set;
    (void)oldset;
    return 0; // Horizon exposes no POSIX signals to applet processes.
}

int getpwuid_r(uid_t uid, struct passwd* entry, char* buffer, size_t buffer_size, struct passwd** result) {
    (void)uid;
    (void)entry;
    (void)buffer;
    (void)buffer_size;
    if (result != NULL)
        *result = NULL;
    return ENOENT;
}

// Mesa's xmlconfig uses POSIX regexes for driver overrides. Horizon has no
// regex implementation; succeed without matching, as nxvk's own smoke shim
// does, so the config parser keeps its defaults instead of treating the
// pattern as an error.
int regcomp(regex_t* expression, const char* pattern, int flags) {
    (void)pattern;
    (void)flags;
    if (expression != NULL)
        expression->re_nsub = 0;
    return 0;
}

int regexec(const regex_t* expression, const char* string, size_t count, regmatch_t matches[], int flags) {
    (void)expression;
    (void)string;
    (void)count;
    (void)matches;
    (void)flags;
    return REG_NOMATCH;
}

void regfree(regex_t* expression) {
    (void)expression;
}

// newlib has no timegm(). Interpret struct tm as UTC (Howard Hinnant's
// days-from-civil algorithm) so timestamp formatting in pinned third-party
// code (implot) works.
time_t timegm(struct tm* tm) {
    int year = tm->tm_year + 1900;
    int month = tm->tm_mon;
    year += month / 12;
    month %= 12;
    if (month < 0) {
        month += 12;
        year -= 1;
    }
    const int64_t y = year - (month <= 1 ? 1 : 0);
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy =
        (153u * (unsigned)(month + (month > 1 ? -2 : 10)) + 2u) / 5u + (unsigned)(tm->tm_mday - 1);
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    const int64_t days = era * 146097 + (int64_t)doe - 719468;
    const int64_t seconds = ((days * 24 + tm->tm_hour) * 60 + tm->tm_min) * 60 + tm->tm_sec;
    return (time_t)seconds;
}

// <dlfcn.h> shim for pinned third-party code. Horizon has no dynamic loader,
// the renderer initialises the static nxvk ICD through volkInitializeCustom,
// so the default volk loader probe is never reached.
void* dlopen(const char* filename, int flags) {
    (void)filename;
    (void)flags;
    return NULL;
}

void* dlsym(void* handle, const char* symbol) {
    (void)handle;
    (void)symbol;
    return NULL;
}

int dlclose(void* handle) {
    (void)handle;
    return -1;
}

char* dlerror(void) {
    static char message[] = "dynamic loading is not available on Horizon";
    return message;
}
